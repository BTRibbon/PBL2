#include "raylib.h"
#include "rlgl.h"
#include <cmath>
#include <cstdio>

#include "datastructures/MenuLookup.h"
#include "datastructures/OrderQueue.h"
#include "datastructures/String.h"
#include "datastructures/Vector.h"
#include "models/AccountRecord.h"
#include "models/Branch.h"
#include "models/Employee.h"
#include "models/Order.h"
#include "models/RestaurantChain.h"
#include "models/Timekeeping.h"
#include "services/DataManager.h"
#include "services/ScheduleService.h"
#include "services/SearchUtils.h"
#include "services/ShiftManager.h"
#include "UI/DutMapUI.h"
#include "UI/ManagementUI.h"
#include "UI/PosUI.h"
#include "UI/ReportUI.h"
#include "UI/StaffManagementUI.h"
#include "UI/UIAnim.h"
#include "UI/UIFont.h"

namespace {

struct NavItem {
	int tabId;
	const char* label;
	const char* hint;
};

// Xây dựng danh sách menu điều hướng theo quyền đa hình của nhân sự đang đăng nhập
Vector<NavItem> buildNavItems(const Employee* user) {
	static const NavItem kAllTabs[] = {
		{0, "Bán hàng (POS)", "Tạo đơn hàng, SĐT khách hàng và hàng đợi tại quầy"},
		{1, "Báo cáo doanh thu", "Xem thống kê doanh thu và đơn hàng theo phân quyền"},
		{2, "Bản đồ & Chi nhánh", "Tìm đường giao hàng tối ưu và quản lý chi nhánh"},
		{3, "Thực đơn & Kho", "Tìm kiếm món ăn, tồn kho nguyên liệu & sửa giờ mở cửa"},
		{4, "Lịch làm & Phân ca", "Tạo ca làm việc, đăng ký ca trực và giám sát độ phủ"},
		{5, "Điểm danh & Chấm công", "Check-in / Check-out theo ca đăng ký và lịch sử chấm công"},
		{6, "Quản lý Nhân sự", "Tìm kiếm, thêm, sửa, xoá tài khoản nhân viên & quản lý"}
	};
	Vector<NavItem> result;
	if (!user) return result;
	for (int i = 0; i < 7; ++i) {
		if (user->canAccessTab(kAllTabs[i].tabId)) {
			result.push_back(kAllTabs[i]);
		}
	}
	return result;
}

// Thiết lập thư mục làm việc về đúng thư mục chứa file thực thi (app/)
bool ensureApplicationWorkingDirectory() {
	const char* appDir = GetApplicationDirectory();
	if (appDir && appDir[0] != '\0') {
		ChangeDirectory(appDir);
	}
	if (FileExists("data/accounts.dat")) return true;
	if (ChangeDirectory("../app") && FileExists("data/accounts.dat")) return true;
	return false;
}

// Đồng bộ danh sách Timekeeping khi thêm/xoá nhân sự mà không làm mất lịch sử chấm công cũ
void syncTimekeepingPool(const Vector<Employee*>& employeePool, Vector<Timekeeping>& timekeepingRecords) {
	for (int i = 0; i < employeePool.size(); ++i) {
		if (!employeePool[i]) continue;
		const String empId = employeePool[i]->getId();
		bool exists = false;
		for (int t = 0; t < timekeepingRecords.size(); ++t) {
			if (timekeepingRecords[t].getEmployeeId() == empId) {
				exists = true;
				break;
			}
		}
		if (!exists) {
			timekeepingRecords.push_back(Timekeeping(empId));
		}
	}
}

// Nạp hàng đợi đơn chờ (OrderQueue) đúng phạm vi chi nhánh được phép của nhân sự đang đăng nhập
void rebuildAuthorizedOrderQueue(const Vector<Order>& orders, const Vector<Branch>& branches,
	const Employee* user, OrderQueue& orderQueue) {
	orderQueue.clear();
	if (!user) return;

	bool isChainMgr = user->canManageAllBranches();
	const Branch* userBranch = nullptr;
	if (!isChainMgr) {
		for (int b = 0; b < branches.size(); ++b) {
			if (branches[b].getId() == user->getBranchId()) {
				userBranch = &branches[b];
				break;
			}
		}
	}

	for (int i = 0; i < orders.size(); ++i) {
		if (orders[i].status != "pending") continue;
		if (isChainMgr) {
			orderQueue.push(orders[i]);
		} else if (userBranch && DataManager::matchBranch(orders[i].branch, *userBranch)) {
			orderQueue.push(orders[i]);
		}
	}
}

} // namespace

int main() {
	SetConfigFlags(FLAG_MSAA_4X_HINT | FLAG_WINDOW_RESIZABLE);
	InitWindow(1280, 760, "Bếp Nhỏ - Hệ Thống Quản Lý Bán Hàng & Chuỗi Nhà Hàng");
	SetWindowMinSize(960, 620);

	if (!ensureApplicationWorkingDirectory()) {
		std::fprintf(stderr, "Không tìm thấy dữ liệu mã hoá data/accounts.dat trong thư mục ứng dụng.\n");
		CloseWindow();
		return 1;
	}

	InitUiFont();
	SetTargetFPS(60);

	// CƠ CHẾ BẢO MẬT PHIÊN LÀM VIỆC (ZERO-PRELOAD BEFORE AUTHENTICATION):
	// Khi vừa mở ứng dụng và chưa đăng nhập, toàn bộ vùng nhớ dữ liệu nghiệp vụ đều RỖNG.
	// Dữ liệu chỉ được giải mã & nạp sau khi xác thực thành công, và được xoá sạch khi đăng xuất.
	Vector<AccountRecord> accounts;
	Employee* currentUser = nullptr;
	Vector<Employee*> employeePool;
	Vector<Timekeeping> timekeepingRecords;
	RestaurantChain chain("Bếp Nhỏ");
	Vector<Branch> branchValues;
	OrderQueue orderQueue;
	Vector<Order> orders;
	MenuLookup menuLookup;
	Vector<Product> products;
	Vector<IngredientType> ingredientTypes;
	ShiftManager shiftManager;
	ScheduleService scheduleService(&shiftManager);

	// Khởi tạo các phân hệ giao diện (UI Modules)
	PosUI posUi;
	ReportUI reportUi;
	DutMapUI dutMapUi;
	StaffManagementUI staffManagementUi;
	ManagementUI managementUi(chain, branchValues, scheduleService, shiftManager,
		timekeepingRecords, employeePool, products, menuLookup, ingredientTypes);

	auto purgeSessionData = [&]() {
		currentUser = nullptr;
		DataManager::clearEmployeePool(employeePool);
		accounts.clear();
		timekeepingRecords.clear();
		branchValues.clear();
		chain.clear();
		orderQueue.clear();
		orders.clear();
		menuLookup.clear();
		products.clear();
		ingredientTypes.clear();
		scheduleService.clear();
		shiftManager.clearAlerts();

		posUi.resetState();
		reportUi.resetState();
		dutMapUi.resetState();
		managementUi.resetState();
		staffManagementUi.resetState();
	};

	auto loadSessionForAuthenticatedUser = [&](const String& authenticatedUsername) -> bool {
		purgeSessionData();

		if (!DataManager::loadAccounts(accounts)) {
			return false;
		}
		DataManager::rebuildEmployeePool(accounts, employeePool, currentUser);
		for (int i = 0; i < employeePool.size(); ++i) {
			if (employeePool[i] && employeePool[i]->getUsername() == authenticatedUsername) {
				currentUser = employeePool[i];
				break;
			}
		}
		if (!currentUser) {
			purgeSessionData();
			return false;
		}

		syncTimekeepingPool(employeePool, timekeepingRecords);
		DataManager::loadAttendance(timekeepingRecords);
		DataManager::loadBranches(branchValues, chain);
		DataManager::loadOrders(orders);
		DataManager::loadMenu(products, menuLookup);
		DataManager::loadIngredients(ingredientTypes);
		DataManager::loadSchedules(scheduleService);
		DataManager::loadInventory(branchValues);

		rebuildAuthorizedOrderQueue(orders, branchValues, currentUser, orderQueue);
		posUi.syncNextOrderId(orders);
		dutMapUi.updateRoute();
		scheduleService.notifyShiftManager(currentUser->canManageAllBranches() ? "ALL" : currentUser->getBranchId());
		return true;
	};

	// Trạng thái phiên đăng nhập & bảo vệ chống dò mật khẩu (Brute-force Cooldown)
	bool loginDialog = true;
	int loginField = 0;
	String usernameInput;
	String passwordInput;
	int failedLoginAttempts = 0;
	double loginLockoutUntil = 0.0;
	int activeTab = 0;

	const String dateLabel = DataManager::currentDateLabel();
	float animationTime = 0.0f;
	String statusMessage = "Vui lòng đăng nhập để mở khoá dữ liệu và sử dụng hệ thống";
	int statusVersion = 0;
	int lastStatusVersion = 0;
	double statusChangeTime = -10.0;
	Anim::ToastType statusType = Anim::ToastType::Info;

	int lastActiveTab = -1;
	double tabChangeTime = -10.0;
	double loginShakeTime = -10.0;
	double loginOpenTime = 0.0;
	bool wasLoginDialog = true;
	float navIndicatorY = -1.0f;

	const Rectangle loginBoxRec = {490, 200, 520, 345};
	const Rectangle loginUserBoxRec = {525, 318, 450, 42};
	const Rectangle loginPassBoxRec = {525, 394, 450, 42};
	const Rectangle loginBtnRec = {525, 462, 450, 46};

	auto attemptLogin = [&]() {
		double now = GetTime();
		if (now < loginLockoutUntil) {
			int remainSec = maxVal(1, static_cast<int>(std::ceil(loginLockoutUntil - now)));
			statusVersion++;
			statusMessage = String("Tạm khoá đăng nhập do nhập sai nhiều lần! Vui lòng thử lại sau ") + toString(remainSec) + " giây.";
			return;
		}

		String trimmedUser = SearchUtils::trimWhitespace(usernameInput);
		if (trimmedUser.empty() || passwordInput.empty()) {
			statusVersion++;
			statusMessage = "Vui lòng nhập đầy đủ Tên đăng nhập và Mật khẩu!";
			return;
		}

		AccountRecord matched{};
		if (DataManager::authenticateAccount(trimmedUser, passwordInput, matched)) {
			if (loadSessionForAuthenticatedUser(matched.username)) {
				failedLoginAttempts = 0;
				loginLockoutUntil = 0.0;
				activeTab = currentUser->canAccessTab(0) ? 0 : 1;
				loginDialog = false;
				usernameInput.clear();
				passwordInput.clear();
				statusVersion++;
				statusMessage = String("Đăng nhập thành công! Xin chào ") + currentUser->getName() +
					" (" + currentUser->getRoleTitle() + ")";
				return;
			}
		}

		failedLoginAttempts++;
		passwordInput.clear();
		if (failedLoginAttempts >= 5) {
			loginLockoutUntil = now + 15.0;
			failedLoginAttempts = 0;
			statusVersion++;
			statusMessage = "Nhập sai 5 lần liên tiếp! Tạm khoá đăng nhập trong 15 giây để bảo mật.";
		} else {
			statusVersion++;
			statusMessage = String("Sai tên đăng nhập hoặc mật khẩu! (Còn ") +
				toString(5 - failedLoginAttempts) + " lần thử)";
		}
	};

	while (!WindowShouldClose()) {
		animationTime += GetFrameTime();
		Anim::BeginFrame();

		// Ràng buộc bảo mật liên tục: nếu chưa có currentUser thì bắt buộc ở màn hình đăng nhập;
		// nếu activeTab vượt quá quyền của currentUser thì đưa về tab hợp lệ ngay lập tức.
		if (!currentUser) {
			loginDialog = true;
		} else if (!currentUser->canAccessTab(activeTab)) {
			activeTab = 0;
		}

		float scale = minVal(GetScreenWidth() / 1280.0f, GetScreenHeight() / 760.0f);
		Vector2 mouse = GetMousePosition();
		mouse.x = (mouse.x - GetScreenWidth() / 2.0f) / scale + 640.0f;
		mouse.y = (mouse.y - GetScreenHeight() / 2.0f) / scale + 380.0f;

		String hoverHint;
		bool dialogConsumed = loginDialog || managementUi.isDialogOpen() ||
			dutMapUi.isModalOpen() || staffManagementUi.isModalOpen();

		// Xử lý cuộn chuột (chỉ hoạt động khi đã xác thực & được cấp quyền truy cập Tab)
		float wheel = GetMouseWheelMove();
		if (std::fabs(wheel) > 0.01f && !dialogConsumed && currentUser && currentUser->canAccessTab(activeTab)) {
			if (activeTab == 0) posUi.handleScroll(mouse, wheel, products);
			else if (activeTab == 1) reportUi.handleScroll(mouse, wheel, branchValues, products, *currentUser);
			else if (activeTab == 2) dutMapUi.handleScroll(mouse, wheel);
			else if (activeTab >= 3 && activeTab <= 5) managementUi.updateScroll(mouse, wheel, activeTab, *currentUser);
			else if (activeTab == 6) staffManagementUi.handleScroll(mouse, wheel);
		}

		Vector<NavItem> navItems = buildNavItems(currentUser);

		// Xử lý sự kiện nhấp chuột trái
		if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
			if (loginDialog || !currentUser) {
				if (CheckCollisionPointRec(mouse, loginUserBoxRec)) loginField = 0;
				if (CheckCollisionPointRec(mouse, loginPassBoxRec)) loginField = 1;
				if (CheckCollisionPointRec(mouse, loginBtnRec)) attemptLogin();
			} else if (staffManagementUi.isModalOpen()) {
				if (staffManagementUi.handleClick(mouse, accounts, branchValues, *currentUser, statusMessage, statusVersion)) {
					DataManager::rebuildEmployeePool(accounts, employeePool, currentUser);
					syncTimekeepingPool(employeePool, timekeepingRecords);
				}
			} else if (dutMapUi.isModalOpen()) {
				if (dutMapUi.handleClick(mouse, branchValues, chain, accounts, currentUser, statusMessage, statusVersion)) {
					DataManager::saveBranches(branchValues);
					DataManager::saveInventory(branchValues, ingredientTypes);
					DataManager::rebuildEmployeePool(accounts, employeePool, currentUser);
					syncTimekeepingPool(employeePool, timekeepingRecords);
				}
			} else if (managementUi.isDialogOpen()) {
				if (managementUi.handleClick(mouse, activeTab, *currentUser)) {
					DataManager::saveBranches(branchValues);
					DataManager::saveMenu(products);
					DataManager::saveIngredients(ingredientTypes);
					DataManager::saveInventory(branchValues, ingredientTypes);
					statusVersion++;
					statusMessage = managementUi.getMessage();
				}
			} else {
				if (CheckCollisionPointRec(mouse, {1140, 38, 112, 30})) {
					staffManagementUi.openChangePassModal();
				}
				for (int n = 0; n < navItems.size(); ++n) {
					Rectangle navRec = {20, 136.0f + static_cast<float>(n) * 52.0f, 180, 44};
					if (CheckCollisionPointRec(mouse, navRec) && currentUser->canAccessTab(navItems[n].tabId)) {
						activeTab = navItems[n].tabId;
						statusVersion++;
						statusMessage = String("Đã mở: ") + navItems[n].label;
					}
				}
				if (CheckCollisionPointRec(mouse, {20, 618, 180, 42})) {
					purgeSessionData();
					activeTab = 0;
					loginDialog = true;
					navIndicatorY = -1.0f;
					usernameInput.clear();
					passwordInput.clear();
					statusVersion++;
					statusMessage = "Đã đăng xuất và xoá dữ liệu phiên làm việc khỏi bộ nhớ";
				} else if (currentUser && currentUser->canAccessTab(activeTab)) {
					if (activeTab == 0) {
						if (posUi.handleClick(mouse, products, menuLookup, branchValues, orders, orderQueue, currentUser, statusMessage, statusVersion)) {
							DataManager::saveOrders(orders);
						}
					} else if (activeTab == 1) {
						reportUi.handleClick(mouse, orders, orderQueue, branchValues, *currentUser, statusMessage, statusVersion);
					} else if (activeTab == 2) {
						if (dutMapUi.handleClick(mouse, branchValues, chain, accounts, currentUser, statusMessage, statusVersion)) {
							DataManager::saveBranches(branchValues);
							DataManager::saveInventory(branchValues, ingredientTypes);
							DataManager::rebuildEmployeePool(accounts, employeePool, currentUser);
							syncTimekeepingPool(employeePool, timekeepingRecords);
						}
					} else if (activeTab >= 3 && activeTab <= 5) {
						if (managementUi.handleClick(mouse, activeTab, *currentUser)) {
							statusVersion++;
							statusMessage = managementUi.getMessage();
							DataManager::saveBranches(branchValues);
							DataManager::saveMenu(products);
							DataManager::saveIngredients(ingredientTypes);
							DataManager::saveInventory(branchValues, ingredientTypes);
							DataManager::saveSchedules(scheduleService);
							DataManager::saveAttendance(timekeepingRecords);
						}
					} else if (activeTab == 6) {
						if (staffManagementUi.handleClick(mouse, accounts, branchValues, *currentUser, statusMessage, statusVersion)) {
							DataManager::rebuildEmployeePool(accounts, employeePool, currentUser);
							syncTimekeepingPool(employeePool, timekeepingRecords);
						}
					}
				}
			}
		}

		// Xử lý bàn phím (định tuyến chặt chẽ theo trạng thái xác thực và phân quyền)
		if (loginDialog || !currentUser) {
			if (IsKeyPressed(KEY_BACKSPACE)) {
				if (loginField == 0 && !usernameInput.empty()) PopUtf8Char(usernameInput);
				if (loginField == 1 && !passwordInput.empty()) PopUtf8Char(passwordInput);
			}
			int keyChar = GetCharPressed();
			while (keyChar > 0) {
				String& input = loginField == 0 ? usernameInput : passwordInput;
				if (keyChar > 32 && keyChar <= 126 && keyChar != '|' && input.size() < 24) {
					input += static_cast<char>(keyChar);
				}
				keyChar = GetCharPressed();
			}
			if (IsKeyPressed(KEY_TAB)) loginField = loginField == 0 ? 1 : 0;
			if (IsKeyPressed(KEY_ENTER)) attemptLogin();
		} else if (staffManagementUi.isModalOpen()) {
			int keyPress = GetKeyPressed();
			int keyChar = GetCharPressed();
			if (staffManagementUi.handleInput(keyPress, keyChar, accounts, *currentUser, statusMessage, statusVersion)) {
				DataManager::rebuildEmployeePool(accounts, employeePool, currentUser);
				syncTimekeepingPool(employeePool, timekeepingRecords);
			}
			while ((keyChar = GetCharPressed()) > 0) {
				if (staffManagementUi.handleInput(0, keyChar, accounts, *currentUser, statusMessage, statusVersion)) {
					DataManager::rebuildEmployeePool(accounts, employeePool, currentUser);
					syncTimekeepingPool(employeePool, timekeepingRecords);
				}
			}
		} else if (dutMapUi.isModalOpen()) {
			int keyPress = GetKeyPressed();
			int keyChar = GetCharPressed();
			if (dutMapUi.handleInput(keyPress, keyChar, branchValues, chain, accounts, currentUser, statusMessage, statusVersion)) {
				DataManager::saveBranches(branchValues);
				DataManager::saveInventory(branchValues, ingredientTypes);
				DataManager::rebuildEmployeePool(accounts, employeePool, currentUser);
				syncTimekeepingPool(employeePool, timekeepingRecords);
			}
			while ((keyChar = GetCharPressed()) > 0) {
				if (dutMapUi.handleInput(0, keyChar, branchValues, chain, accounts, currentUser, statusMessage, statusVersion)) {
					DataManager::saveBranches(branchValues);
					DataManager::saveInventory(branchValues, ingredientTypes);
					DataManager::rebuildEmployeePool(accounts, employeePool, currentUser);
					syncTimekeepingPool(employeePool, timekeepingRecords);
				}
			}
		} else if (managementUi.isDialogOpen()) {
			int keyChar = GetCharPressed();
			int keyPress = GetKeyPressed();
			if (managementUi.updateInput(keyPress, keyChar, activeTab, *currentUser)) {
				DataManager::saveBranches(branchValues);
				DataManager::saveMenu(products);
				DataManager::saveIngredients(ingredientTypes);
				DataManager::saveInventory(branchValues, ingredientTypes);
				statusVersion++;
				statusMessage = managementUi.getMessage();
			}
			while ((keyChar = GetCharPressed()) > 0) {
				if (managementUi.updateInput(0, keyChar, activeTab, *currentUser)) {
					DataManager::saveBranches(branchValues);
					DataManager::saveMenu(products);
					DataManager::saveIngredients(ingredientTypes);
					DataManager::saveInventory(branchValues, ingredientTypes);
					statusVersion++;
					statusMessage = managementUi.getMessage();
				}
			}
		} else if (currentUser->canAccessTab(activeTab)) {
			if (activeTab == 0 && posUi.isInputFocused()) {
				int keyPress = GetKeyPressed();
				int keyChar = GetCharPressed();
				posUi.handleInput(keyPress, keyChar);
				while ((keyChar = GetCharPressed()) > 0) {
					posUi.handleInput(0, keyChar);
				}
			} else if ((activeTab == 3 || activeTab == 4) && managementUi.isInputFocused(activeTab)) {
				int keyPress = GetKeyPressed();
				int keyChar = GetCharPressed();
				managementUi.updateInput(keyPress, keyChar, activeTab, *currentUser);
				while ((keyChar = GetCharPressed()) > 0) {
					managementUi.updateInput(0, keyChar, activeTab, *currentUser);
				}
			} else if (activeTab == 6 && staffManagementUi.isInputFocused()) {
				int keyPress = GetKeyPressed();
				int keyChar = GetCharPressed();
				staffManagementUi.handleInput(keyPress, keyChar, accounts, *currentUser, statusMessage, statusVersion);
				while ((keyChar = GetCharPressed()) > 0) {
					staffManagementUi.handleInput(0, keyChar, accounts, *currentUser, statusMessage, statusVersion);
				}
			}
		}

		// Cập nhật hiệu ứng chuyển cảnh & thông báo Toast
		if (statusVersion != lastStatusVersion) {
			lastStatusVersion = statusVersion;
			statusChangeTime = GetTime();
			statusType = Anim::Classify(statusMessage);
			if (!statusMessage.startsWith("Đã mở:")) {
				Anim::PushToast(statusMessage, statusType);
			}
			if (loginDialog && statusType == Anim::ToastType::Error) loginShakeTime = GetTime();
		}
		if (activeTab != lastActiveTab) {
			lastActiveTab = activeTab;
			tabChangeTime = GetTime();
		}
		if (loginDialog && !wasLoginDialog) loginOpenTime = GetTime();
		if (!loginDialog && wasLoginDialog) tabChangeTime = GetTime();
		wasLoginDialog = loginDialog;

		const Vector2 uiMouse = dialogConsumed ? Vector2{-10000.0f, -10000.0f} : mouse;
		const Color green{35, 105, 78, 255};
		const Color darkGreen{35, 55, 53, 255};
		const Color muted{90, 100, 94, 255};

		// VẼ GIAO DIỆN (DRAWING)
		BeginDrawing();
		BeginMode2D({{GetScreenWidth() / 2.0f, GetScreenHeight() / 2.0f}, {640, 380}, 0, scale});
		ClearBackground({245, 241, 232, 255});

		// Thanh tiêu đề trên cùng (Header Bar)
		DrawRectangle(0, 0, 1280, 88, {35, 55, 53, 255});
		DrawRectangle(0, 85, static_cast<int>(1280.0f * (0.96f + 0.04f * std::sin(animationTime * 2.0f))), 3, {248, 218, 154, 255});
		DrawUiText("BẾP NHỎ", 28, 16, 26, {248, 218, 154, 255});
		DrawUiText("HỆ THỐNG QUẢN LÝ BÁN HÀNG & CHUỖI NHÀ HÀNG", 28, 52, 13, {190, 208, 196, 255});

		DrawUiTextRight(dateLabel.c_str(), 1252, 16, 13, {224, 232, 222, 255});
		if (currentUser && !loginDialog) {
			String userBadge = String(currentUser->getRoleTitle()) + ": " + currentUser->getName();
			DrawUiTextRight(userBadge.c_str(), 1125, 46, 13, {248, 218, 154, 255});
			Rectangle chgPassBtn = {1140, 38, 112, 30};
			Rectangle chgPassV = Anim::Button(chgPassBtn, Color{55, 78, 72, 255}, Color{70, 96, 90, 255}, uiMouse, true, 0.25f);
			DrawRectangleRoundedLines(chgPassV, 0.25f, 4, Color{248, 218, 154, 180});
			DrawUiTextInRect("ĐỔI MK", chgPassV, 12, Color{248, 218, 154, 255}, 0, 4.0f);
		} else {
			DrawUiTextRight("CHƯA XÁC THỰC PHIÊN", 1252, 46, 13, {248, 185, 130, 255});
		}

		// Thanh điều hướng bên trái (Sidebar)
		DrawRectangle(0, 88, 220, 672, {224, 231, 220, 255});
		DrawLine(220, 88, 220, 760, Color{208, 216, 205, 255});
		DrawUiText("DANH MỤC CHỨC NĂNG", 24, 108, 12, {85, 104, 95, 255});

		if (currentUser && !loginDialog) {
			int activeIndex = -1;
			for (int n = 0; n < navItems.size(); ++n) {
				if (activeTab == navItems[n].tabId) activeIndex = n;
			}
			if (activeIndex >= 0) {
				float targetY = 136.0f + static_cast<float>(activeIndex) * 52.0f;
				navIndicatorY = navIndicatorY < 0.0f ? targetY : Anim::Smooth(navIndicatorY, targetY, 16.0f);
			}

			for (int n = 0; n < navItems.size(); ++n) {
				Rectangle navRec = {18, 136.0f + static_cast<float>(n) * 52.0f, 184, 44};
				bool isActive = (activeTab == navItems[n].tabId);
				if (CheckCollisionPointRec(uiMouse, navRec)) hoverHint = navItems[n].hint;
				if (!isActive) {
					Anim::Button(navRec, Color{224, 231, 220, 255}, Color{208, 220, 206, 255}, uiMouse, true, 0.22f, false);
				}
			}

			if (activeIndex >= 0) {
				Rectangle pill = {18, navIndicatorY, 184, 44};
				DrawRectangleRounded({pill.x + 1, pill.y + 3, pill.width, pill.height}, 0.22f, 6, Color{20, 40, 30, 40});
				DrawRectangleRounded(pill, 0.22f, 6, Color{35, 55, 53, 255});
				float barPulse = 0.5f + 0.5f * std::sin(animationTime * 3.0f);
				DrawRectangleRounded({pill.x + 6, pill.y + 10, 4, pill.height - 20}, 0.5f, 4,
					Anim::LerpColor(Color{248, 218, 154, 255}, Color{255, 236, 190, 255}, barPulse));
			}

			for (int n = 0; n < navItems.size(); ++n) {
				Rectangle navRec = {18, 136.0f + static_cast<float>(n) * 52.0f, 184, 44};
				bool isActive = (activeTab == navItems[n].tabId);
				float nudge = isActive ? 4.0f : 4.0f * Anim::HoverAmount(navRec);
				Rectangle textRec = {navRec.x + nudge, navRec.y, navRec.width - nudge, navRec.height};
				float overlap = 1.0f - clampVal(std::fabs(navIndicatorY - navRec.y) / 44.0f, 0.0f, 1.0f);
				Color txt = Anim::LerpColor(Color{32, 55, 47, 255}, RAYWHITE, isActive ? 1.0f : overlap);
				DrawUiTextInRect(navItems[n].label, textRec, 13, txt, -1, 14.0f);
			}

			Rectangle logoutRec = {18, 618, 184, 42};
			if (CheckCollisionPointRec(uiMouse, logoutRec)) hoverHint = "Đăng xuất và xoá dữ liệu phiên khỏi bộ nhớ";
			Rectangle lv = Anim::Button(logoutRec, Color{242, 228, 218, 255}, Color{250, 210, 198, 255}, uiMouse, true, 0.22f);
			DrawRectangleRoundedLines(lv, 0.22f, 4, Color{220, 175, 165, 255});
			DrawUiTextInRect("ĐĂNG XUẤT", lv, 13, Color{185, 55, 45, 255}, 0, 10.0f);
		} else {
			DrawUiTextWrapped("Danh mục chức năng và dữ liệu nghiệp vụ được khoá cho đến khi xác thực tài khoản hợp lệ.",
				{24, 142, 172, 120}, 12, muted);
		}

		DrawRectangleRounded({16, 676, 188, 66}, 0.15f, 4, Color{214, 223, 210, 255});
		DrawUiText("TRẠNG THÁI BẢO MẬT", 28, 688, 11, {65, 84, 75, 255});
		{
			Color dotCol = (currentUser && !loginDialog) ? Color{35, 135, 90, 255} : Color{190, 120, 45, 255};
			float pulse = 0.5f + 0.5f * std::sin(animationTime * 3.2f);
			DrawCircleV({33, 719}, 6.0f + 3.0f * pulse, Anim::WithAlpha(dotCol, 0.25f * (1.0f - pulse)));
			DrawCircleV({33, 719}, 4.0f, dotCol);
		}
		DrawUiTextFitted((currentUser && !loginDialog) ? "Phiên đã xác thực (.dat)" : "Đang khoá phiên (Chờ ĐN)",
			44, 712, 150, 11.5f, (currentUser && !loginDialog) ? Color{35, 105, 78, 255} : Color{160, 95, 35, 255});

		// CHỈ VẼ NỘI DUNG NGHIỆP VỤ KHI ĐÃ XÁC THỰC HỢP LỆ & ĐỦ QUYỀN TRUY CẬP TAB
		if (currentUser && !loginDialog && currentUser->canAccessTab(activeTab)) {
			float tabT = Anim::EaseOutCubic(static_cast<float>((GetTime() - tabChangeTime) / 0.32));
			rlPushMatrix();
			rlTranslatef(0.0f, (1.0f - tabT) * 16.0f, 0.0f);

			if (activeTab == 0) {
				posUi.draw(uiMouse, mouse, products, menuLookup, branchValues, orderQueue, currentUser, statusChangeTime);
			} else if (activeTab == 1) {
				reportUi.draw(uiMouse, orders, orderQueue, branchValues, products, *currentUser);
			} else if (activeTab == 2) {
				dutMapUi.draw(uiMouse, branchValues, currentUser);
			} else if (activeTab >= 3 && activeTab <= 5) {
				managementUi.draw(uiMouse, mouse, activeTab, *currentUser);
			} else if (activeTab == 6) {
				staffManagementUi.draw(uiMouse, mouse, accounts, branchValues, *currentUser);
			}

			rlPopMatrix();
		}

		// Thanh trạng thái dưới cùng (Status Bar)
		DrawRectangle(220, 722, 1060, 38, Color{236, 232, 222, 255});
		DrawLine(220, 722, 1280, 722, Color{218, 214, 204, 255});
		Anim::DrawStatusIcon({240, 741}, 7.0f, statusType, 1.0f);
		DrawUiTextFitted(statusMessage.c_str(), 255, 733, 1000, 13, Anim::ToastColor(statusType));

		// Màn hình Đăng nhập Độc lập (không hiển thị bất kỳ dữ liệu nội bộ nào phía sau)
		if (loginDialog || !currentUser) {
			float loginAge = static_cast<float>(GetTime() - loginOpenTime);
			float fade = Anim::EaseOutCubic(clampVal(loginAge / 0.35f, 0.0f, 1.0f));
			float pop = Anim::EaseOutBack(clampVal(loginAge / 0.38f, 0.0f, 1.0f));

			DrawRectangle(220, 88, 1060, 634, Color{238, 235, 226, 255});

			float shakeX = 0.0f;
			double shakeAge = GetTime() - loginShakeTime;
			if (shakeAge < 0.45) {
				shakeX = static_cast<float>(std::sin(shakeAge * 45.0) * 8.0 * (1.0 - shakeAge / 0.45));
			}

			float cx = loginBoxRec.x + loginBoxRec.width * 0.5f;
			float cy = loginBoxRec.y + loginBoxRec.height * 0.5f;
			const Rectangle& cardRec = loginBoxRec;
			const Rectangle& actualUserBox = loginUserBoxRec;
			const Rectangle& actualPassBox = loginPassBoxRec;
			const Rectangle& actualBtnRec = loginBtnRec;

			rlPushMatrix();
			rlTranslatef(cx + shakeX, cy, 0.0f);
			float s = 0.88f + 0.12f * pop;
			rlScalef(s, s, 1.0f);
			rlTranslatef(-cx, -cy, 0.0f);

			DrawRectangleRounded({cardRec.x + 2, cardRec.y + 8, cardRec.width, cardRec.height}, 0.05f, 8,
				Color{0, 0, 0, static_cast<unsigned char>(38.0f * fade)});
			DrawRectangleRounded(cardRec, 0.05f, 8, {252, 250, 244, 255});
			DrawRectangleRoundedLines(cardRec, 0.05f, 8, green);

			DrawUiTextFitted("XÁC THỰC ĐĂNG NHẬP HỆ THỐNG", cardRec.x + 35, cardRec.y + 28, 450, 21, darkGreen);
			DrawUiTextFitted("Dữ liệu mã hoá chỉ được giải mã & nạp theo phân quyền sau khi đăng nhập",
				cardRec.x + 35, cardRec.y + 58, 450, 12, muted);

			DrawUiText("Tên đăng nhập:", cardRec.x + 35, cardRec.y + 94, 13, {54, 66, 58, 255});
			DrawUiInputBox(actualUserBox, usernameInput, "Nhập tên tài khoản...", loginField == 0, mouse);

			DrawUiText("Mật khẩu:", cardRec.x + 35, cardRec.y + 170, 13, {54, 66, 58, 255});
			DrawUiInputBox(actualPassBox, passwordInput, "Nhập mật khẩu...", loginField == 1, mouse, true);

			bool isLocked = (GetTime() < loginLockoutUntil);
			int lockRemain = isLocked ? maxVal(1, static_cast<int>(std::ceil(loginLockoutUntil - GetTime()))) : 0;
			String btnLabel = isLocked
				? (String("TẠM KHOÁ BẢO MẬT (") + toString(lockRemain) + "s)")
				: String("ĐĂNG NHẬP HỆ THỐNG");
			Rectangle loginBtnV = Anim::Button(actualBtnRec, isLocked ? Color{165, 110, 60, 255} : green,
				BrightenColor(green, 24), mouse, !isLocked, 0.2f);
			DrawUiTextInRect(btnLabel.c_str(), loginBtnV, 14, RAYWHITE, 0, 12.0f);

			DrawUiTextCenterFitted("Phím Tab: Chuyển ô  •  Phím Enter: Đăng nhập", cx, cardRec.y + 318, 440, 11.5f, muted);
			rlPopMatrix();
		}

		if (currentUser && !loginDialog) {
			staffManagementUi.drawChangePassModal(mouse, *currentUser);
		}

		Anim::DrawToasts();

		if (!hoverHint.empty()) {
			float tooltipWidth = MeasureUiText(hoverHint.c_str(), 12) + 24.0f;
			float tooltipX = clampVal(mouse.x + 14.0f, 8.0f, 1272.0f - tooltipWidth);
			float tooltipY = maxVal(mouse.y - 34.0f, 92.0f);
			Rectangle tipRec = {tooltipX, tooltipY, tooltipWidth, 26};
			DrawRectangleRounded(tipRec, 0.25f, 4, {35, 55, 53, 245});
			DrawUiTextInRect(hoverHint.c_str(), tipRec, 12, RAYWHITE, 0, 8.0f);
		}

		EndMode2D();
		EndDrawing();
	}

	purgeSessionData();
	UnloadUiFont();
	CloseWindow();
	return 0;
}
