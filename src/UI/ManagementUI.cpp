#include "ManagementUI.h"
#include "UIFont.h"
#include "UIAnim.h"
#include "../services/SearchUtils.h"
#include "rlgl.h"

#include <cctype>
#include <cmath>
#include <cstdio>

namespace {
const Color darkGreen{35, 55, 53, 255};
const Color green{35, 105, 78, 255};
const Color muted{104, 115, 108, 255};
const Color panel{255, 255, 255, 255};
const Color panelAlt{248, 250, 248, 255};
const Color amber{180, 110, 40, 255};
const Color danger{195, 65, 50, 255};

static bool validDate(const String& value) {
	if (value.size() != 10 || value[4] != '-' || value[7] != '-') return false;
	for (int i = 0; i < 10; ++i) {
		if (i == 4 || i == 7) continue;
		if (!std::isdigit(static_cast<unsigned char>(value[i]))) return false;
	}
	int year = value.substr(0, 4).toInt(0);
	int month = value.substr(5, 2).toInt(0);
	int day = value.substr(8, 2).toInt(0);
	if (year < 2020 || year > 2100) return false;
	if (month < 1 || month > 12) return false;
	int daysInMonth[] = {0, 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
	bool leap = (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
	if (leap) daysInMonth[2] = 29;
	return day >= 1 && day <= daysInMonth[month];
}

static bool validTime(const String& value) {
	if (value.size() != 5 || value[2] != ':') return false;
	if (!std::isdigit(static_cast<unsigned char>(value[0])) ||
		!std::isdigit(static_cast<unsigned char>(value[1])) ||
		!std::isdigit(static_cast<unsigned char>(value[3])) ||
		!std::isdigit(static_cast<unsigned char>(value[4]))) return false;
	int hours = value.substr(0, 2).toInt(99);
	int minutes = value.substr(3, 2).toInt(99);
	return hours >= 0 && hours < 24 && minutes >= 0 && minutes < 60;
}

struct StaffAttendanceRow {
	String empId;
	String empName;
	String branchId;
	AttendanceRecord record;
};
} // namespace

ManagementUI::ManagementUI(RestaurantChain& restaurantChain, Vector<Branch>& branchValues,
	ScheduleService& service, ShiftManager& manager, Vector<Timekeeping>& records,
	Vector<Employee*>& employeeUsers, Vector<Product>& productList, MenuLookup& lookup,
	Vector<IngredientType>& ingredients)
	: chain(restaurantChain), branches(branchValues), scheduleService(service),
	  shiftManager(manager), timekeepingRecords(records), employees(employeeUsers),
	  products(productList), menuLookup(lookup), ingredientTypes(ingredients) {
	String ts = DataManager::currentTimestamp();
	dateInput = ts.size() >= 10 ? ts.substr(0, 10) : String("2026-11-30");
}

void ManagementUI::resetState() {
	message.clear();
	menuSearch.clear();
	isMenuSearchFocused = false;
	ingredientSearch.clear();
	isIngSearchFocused = false;
	String ts = DataManager::currentTimestamp();
	dateInput = ts.size() >= 10 ? ts.substr(0, 10) : String("2026-11-30");
	startInput = "08:00";
	endInput = "16:00";
	requiredStaffInput = 2;
	focusedField = -1;
	scheduleBranchIndex = 0;
	scheduleFilterBranch = -1;
	scheduleFilterScroll = 0;
	attendanceSubTab = 0;
	selectedCheckInShiftIdx = 0;
	myShiftPillScroll = 0;
	attendanceBranchFilter = -1;
	attendanceBranchScroll = 0;
	staffAttendanceScroll = 0;
	managementSubTab = 0;
	selectedInventoryBranch = 0;
	menuScrollOffset = 0;
	ingredientScrollOffset = 0;
	invBranchScrollOffset = 0;
	scheduleScrollOffset = 0;
	attendanceScrollOffset = 0;
	isMenuDialogOpen = false;
	isIngredientDialogOpen = false;
	isHoursDialogOpen = false;
}

Timekeeping* ManagementUI::getOrCreateTimekeeping(const String& empId) {
	for (int i = 0; i < timekeepingRecords.size(); ++i) {
		if (timekeepingRecords[i].getEmployeeId() == empId) {
			return &timekeepingRecords[i];
		}
	}
	timekeepingRecords.push_back(Timekeeping(empId));
	return &timekeepingRecords[timekeepingRecords.size() - 1];
}

const Timekeeping* ManagementUI::findTimekeeping(const String& empId) const {
	for (int i = 0; i < timekeepingRecords.size(); ++i) {
		if (timekeepingRecords[i].getEmployeeId() == empId) {
			return &timekeepingRecords[i];
		}
	}
	return nullptr;
}

const Employee* ManagementUI::findEmployeeById(const String& empId) const {
	for (int i = 0; i < employees.size(); ++i) {
		if (employees[i] && employees[i]->getId() == empId) {
			return employees[i];
		}
	}
	return nullptr;
}

String ManagementUI::formatAssignedStaffSummary(const Schedule& schedule) const {
	const Vector<String>& ids = schedule.getEmployeeIds();
	if (ids.empty()) return "Chưa có nhân viên đăng ký";
	String summary;
	for (int i = 0; i < ids.size(); ++i) {
		if (i > 0) summary += ", ";
		const Employee* emp = findEmployeeById(ids[i]);
		if (emp) {
			summary += emp->getName() + " (" + ids[i] + ")";
		} else {
			summary += ids[i];
		}
	}
	return summary;
}

Vector<int> ManagementUI::buildFilteredMenuIndices() const {
	Vector<int> indices;
	for (int i = 0; i < products.size(); ++i) {
		const Product& p = products[i];
		String searchable = p.name + " " + p.code + " " + p.category;
		if (SearchUtils::matchesQuery(searchable, menuSearch)) {
			indices.push_back(i);
		}
	}
	return indices;
}

Vector<int> ManagementUI::buildFilteredIngredientIndices() const {
	Vector<int> indices;
	for (int i = 0; i < ingredientTypes.size(); ++i) {
		const IngredientType& ing = ingredientTypes[i];
		String searchable = ing.name + " " + ing.id + " " + ing.unit;
		if (SearchUtils::matchesQuery(searchable, ingredientSearch)) {
			indices.push_back(i);
		}
	}
	return indices;
}

Vector<Schedule*> ManagementUI::buildVisibleSchedules(const Employee& currentUser) const {
	Vector<Schedule*> visible;
	bool isChainMgr = currentUser.canManageAllBranches();
	const Vector<Schedule*>& allSchedules = scheduleService.getSchedules();

	String filterBranchId;
	if (isChainMgr && scheduleFilterBranch >= 0 && scheduleFilterBranch < branches.size()) {
		filterBranchId = branches[scheduleFilterBranch].getId();
	}

	for (int i = 0; i < allSchedules.size(); ++i) {
		Schedule* schedule = allSchedules[i];
		if (!schedule) continue;
		if (isChainMgr) {
			if (!filterBranchId.empty() && schedule->getBranchId() != filterBranchId) continue;
			visible.push_back(schedule);
		} else if (schedule->getBranchId() == currentUser.getBranchId() || schedule->getBranchId() == "ALL") {
			visible.push_back(schedule);
		}
	}
	return visible;
}

Vector<Schedule*> ManagementUI::buildUserAssignedSchedules(const Employee& currentUser) const {
	Vector<Schedule*> assigned;
	const Vector<Schedule*>& allSchedules = scheduleService.getSchedules();
	for (int i = 0; i < allSchedules.size(); ++i) {
		Schedule* s = allSchedules[i];
		if (s && s->hasEmployee(currentUser.getId())) {
			assigned.push_back(s);
		}
	}
	return assigned;
}

void ManagementUI::drawButton(Rectangle bounds, const char* label, Vector2 mouse, bool enabled, Color bgColor) const {
	Rectangle v = Anim::Button(bounds, bgColor, mouse, enabled, 0.25f);
	DrawUiTextInRect(label, v, 13, RAYWHITE, 0, 6.0f);
}

void ManagementUI::drawPill(Rectangle bounds, const char* label, Vector2 mouse, bool selected, float fontSize) const {
	Color base = selected ? green : Color{232, 238, 233, 255};
	Color hover = selected ? BrightenColor(green, 14) : Color{212, 226, 216, 255};
	Rectangle v = Anim::Button(bounds, base, hover, mouse, true, 0.25f, !selected);
	DrawUiTextInRect(label, v, fontSize, selected ? RAYWHITE : darkGreen, 0, 6.0f);
}

float ManagementUI::beginDialogTransition(Rectangle dialog) const {
	float t = static_cast<float>((GetTime() - dialogOpenTime) / 0.28);
	float e = Anim::EaseOutBack(t);
	float fade = Anim::EaseOutCubic(t);
	DrawRectangle(0, 0, 1280, 760, Color{0, 0, 0, static_cast<unsigned char>(140.0f * fade)});
	float s = 0.9f + 0.1f * e;
	float cx = dialog.x + dialog.width * 0.5f;
	float cy = dialog.y + dialog.height * 0.5f;
	rlPushMatrix();
	rlTranslatef(cx, cy + (1.0f - fade) * 18.0f, 0.0f);
	rlScalef(s, s, 1.0f);
	rlTranslatef(-cx, -cy, 0.0f);
	DrawRectangleRounded({dialog.x + 2, dialog.y + 10, dialog.width, dialog.height}, 0.05f, 8, Color{0, 0, 0, static_cast<unsigned char>(50.0f * fade)});
	return fade;
}

void ManagementUI::endDialogTransition() const {
	rlPopMatrix();
}

void ManagementUI::drawManagementHeader(const char* title, const char* subtitle) const {
	String fullTitle = String(title) + " - " + chain.getName();
	DrawUiTextFitted(fullTitle.c_str(), 245, 104, 1000, 24, darkGreen);
	DrawUiTextFitted(subtitle, 245, 134, 1000, 13, muted);
}

void ManagementUI::drawMenuTab(Vector2 mouse, Vector2 rawMouse, Employee& currentUser) {
	bool canEditMenu = currentUser.canManageAllBranches();

	Rectangle searchBox = {698, 154, canEditMenu ? 326.0f : 547.0f, 34};
	DrawUiSearchBox(searchBox, menuSearch, "Tìm tên món, mã món, phân loại (có/không dấu)...", isMenuSearchFocused, rawMouse);

	if (canEditMenu) {
		drawButton({1035, 154, 210, 34}, "+ THÊM MÓN MỚI", mouse, true, green);
	}

	Vector<int> filteredIndices = buildFilteredMenuIndices();
	const int visibleRows = 8;
	int total = filteredIndices.size();
	int maxScroll = maxVal(0, total - visibleRows);
	menuScrollOffset = clampVal(menuScrollOffset, 0, maxScroll);

	int firstIdx = total == 0 ? 0 : menuScrollOffset + 1;
	int lastIdx = minVal(total, menuScrollOffset + visibleRows);
	String countText = String("DANH SÁCH MÓN ĂN (") + toString(firstIdx) + "-" +
		toString(lastIdx) + " / " + toString(total) + " món phù hợp  •  Bảng băm MenuLookup: " +
		toString(menuLookup.size()) + " mục)";
	DrawUiTextFitted(countText.c_str(), 245, 200, 880, 13, darkGreen);

	if (total > visibleRows) {
		Anim::ArrowButton({1160, 194, 34, 28}, Anim::ArrowDir::Up, mouse, menuScrollOffset > 0, darkGreen);
		Anim::ArrowButton({1200, 194, 34, 28}, Anim::ArrowDir::Down, mouse, menuScrollOffset < maxScroll, darkGreen);
	}

	int tableY = 232;
	DrawRectangle(245, tableY, 985, 34, Color{232, 238, 233, 255});
	DrawUiText("MÃ MÓN", 265, tableY + 9, 12, darkGreen);
	DrawUiText("TÊN MÓN ĂN", 375, tableY + 9, 12, darkGreen);
	DrawUiText("PHÂN LOẠI", 685, tableY + 9, 12, darkGreen);
	DrawUiText("ĐƠN GIÁ", 855, tableY + 9, 12, darkGreen);
	DrawUiText("THAO TÁC", 1040, tableY + 9, 12, darkGreen);

	if (filteredIndices.empty()) {
		DrawRectangle(245, tableY + 38, 985, 80, panel);
		DrawRectangleLines(245, tableY + 38, 985, 80, Color{232, 236, 232, 255});
		DrawUiTextCenterFitted("Không tìm thấy món ăn nào khớp từ khoá tìm kiếm.", 737, tableY + 68, 900, 13, muted);
	}

	int rowY = tableY + 38;
	for (int r = 0; r < visibleRows; ++r) {
		int fPos = menuScrollOffset + r;
		if (fPos >= total) break;
		int i = filteredIndices[fPos];

		Rectangle rowRec = {245, static_cast<float>(rowY), 985, 46};
		bool rowHover = CheckCollisionPointRec(mouse, rowRec) && !isDialogOpen();
		DrawRectangleRec(rowRec, rowHover ? Color{240, 247, 242, 255} : ((fPos % 2 == 0) ? panel : panelAlt));
		DrawRectangleLines(245, rowY, 985, 46, Color{232, 236, 232, 255});

		Rectangle codeBadge = {262, static_cast<float>(rowY + 10), 82, 26};
		DrawRectangleRounded(codeBadge, 0.2f, 4, Color{238, 243, 240, 255});
		DrawUiTextInRect(products[i].code.c_str(), codeBadge, 13, darkGreen, 0, 4.0f);

		DrawUiTextFitted(products[i].name.c_str(), 375, rowY + 15, 290, 14, Color{45, 56, 50, 255});

		Rectangle catBadge = {680, static_cast<float>(rowY + 10), 125, 26};
		DrawRectangleRounded(catBadge, 0.25f, 4, Color{238, 243, 240, 255});
		DrawUiTextInRect(products[i].category.c_str(), catBadge, 12, Color{60, 95, 75, 255}, 0, 6.0f);

		DrawUiTextFitted(DataManager::formatCurrency(products[i].price).c_str(), 855, rowY + 15, 150, 14, green);

		if (canEditMenu) {
			drawButton({1025, static_cast<float>(rowY + 8), 86, 30}, "Sửa", mouse, true, amber);
			drawButton({1121, static_cast<float>(rowY + 8), 86, 30}, "Xoá", mouse, true, danger);
		} else {
			DrawUiText("Chỉ xem", 1045, rowY + 15, 13, muted);
		}

		rowY += 48;
	}

	DrawVerticalScrollbar({1236, static_cast<float>(tableY + 38), 8, static_cast<float>(visibleRows * 48 - 2)},
		total, visibleRows, menuScrollOffset);

	if (!canEditMenu) {
		DrawUiTextFitted("Lưu ý: Chỉ Giám đốc chuỗi (ChainManager) mới có quyền thêm, sửa, xoá món ăn.",
			245, 665, 980, 13, amber);
	}
}

void ManagementUI::drawMenuDialog(Vector2 mouse) {
	if (!isMenuDialogOpen) return;

	Rectangle dialog = {380, 135, 520, 460};
	beginDialogTransition(dialog);
	DrawRectangleRounded(dialog, 0.05f, 8, panel);
	DrawRectangleRoundedLines(dialog, 0.05f, 8, green);

	const char* dialogTitle = menuDialogMode == 0 ? "THÊM MÓN ĂN MỚI (GIÁM ĐỐC CHUỖI)" : "CHỈNH SỬA MÓN ĂN";
	DrawUiTextFitted(dialogTitle, dialog.x + 30, dialog.y + 22, 460, 19, darkGreen);
	DrawUiTextFitted("Điền thông tin bên dưới rồi nhấn Lưu (hoặc phím Enter)", dialog.x + 30, dialog.y + 50, 460, 12, muted);

	DrawUiText("Mã món (Ví dụ: M113):", dialog.x + 30, dialog.y + 84, 13, darkGreen);
	Rectangle codeBox = {dialog.x + 30, dialog.y + 108, 460, 38};
	DrawUiInputBox(codeBox, menuCodeInput, "Nhập mã món...", menuDialogField == 0, mouse);

	DrawUiText("Tên món ăn:", dialog.x + 30, dialog.y + 158, 13, darkGreen);
	Rectangle nameBox = {dialog.x + 30, dialog.y + 182, 460, 38};
	DrawUiInputBox(nameBox, menuNameInput, "Nhập tên món ăn...", menuDialogField == 1, mouse);

	DrawUiText("Phân loại:", dialog.x + 30, dialog.y + 232, 13, darkGreen);
	const char* categories[] = {"Món chính", "Đồ uống", "Tráng miệng"};
	for (int c = 0; c < 3; ++c) {
		Rectangle catPill = {dialog.x + 30 + c * 156.0f, dialog.y + 256, 146, 34};
		drawPill(catPill, categories[c], mouse, menuCategoryInput == categories[c]);
	}

	DrawUiText("Đơn giá (VNĐ):", dialog.x + 30, dialog.y + 304, 13, darkGreen);
	Rectangle priceBox = {dialog.x + 30, dialog.y + 328, 460, 38};
	DrawUiInputBox(priceBox, menuPriceInput, "Nhập giá bán (VD: 45000)...", menuDialogField == 3, mouse);

	DrawUiTextFitted("Phím Tab: Chuyển ô  •  Enter: Lưu  •  Esc: Đóng", dialog.x + 30, dialog.y + 375, 460, 12, muted);

	drawButton({dialog.x + 30, dialog.y + 402, 220, 40}, "LƯU MÓN ĂN", mouse, true, green);
	drawButton({dialog.x + 270, dialog.y + 402, 220, 40}, "HỦY BỎ", mouse, true, Color{150, 160, 152, 255});
	endDialogTransition();
}

void ManagementUI::drawIngredientDialog(Vector2 mouse) {
	if (!isIngredientDialogOpen) return;

	Rectangle dialog = {380, 135, 520, 460};
	beginDialogTransition(dialog);
	DrawRectangleRounded(dialog, 0.05f, 8, panel);
	DrawRectangleRoundedLines(dialog, 0.05f, 8, green);

	DrawUiTextFitted("THÊM LOẠI NGUYÊN LIỆU MỚI", dialog.x + 30, dialog.y + 22, 460, 19, darkGreen);
	DrawUiTextFitted("Nguyên liệu mới sẽ được áp dụng cho toàn bộ chuỗi chi nhánh", dialog.x + 30, dialog.y + 50, 460, 12, muted);

	DrawUiText("Mã nguyên liệu (VD: SUGAR, TEA):", dialog.x + 30, dialog.y + 84, 13, darkGreen);
	Rectangle idBox = {dialog.x + 30, dialog.y + 108, 460, 38};
	DrawUiInputBox(idBox, ingIdInput, "Nhập mã nguyên liệu viết hoa...", ingDialogField == 0, mouse);

	DrawUiText("Tên nguyên liệu:", dialog.x + 30, dialog.y + 158, 13, darkGreen);
	Rectangle nameBox = {dialog.x + 30, dialog.y + 182, 460, 38};
	DrawUiInputBox(nameBox, ingNameInput, "Nhập tên nguyên liệu (VD: Đường cát)...", ingDialogField == 1, mouse);

	DrawUiText("Đơn vị tính:", dialog.x + 30, dialog.y + 232, 13, darkGreen);
	const char* units[] = {"kg", "lít", "hộp", "gói"};
	for (int u = 0; u < 4; ++u) {
		Rectangle uPill = {dialog.x + 30 + u * 116.0f, dialog.y + 256, 108, 34};
		drawPill(uPill, units[u], mouse, ingUnitInput == units[u]);
	}

	DrawUiText("Số lượng tồn khởi tạo cho mỗi chi nhánh:", dialog.x + 30, dialog.y + 304, 13, darkGreen);
	Rectangle stockBox = {dialog.x + 30, dialog.y + 328, 460, 38};
	DrawUiInputBox(stockBox, ingInitialStockInput, "Nhập số lượng ban đầu (VD: 50)...", ingDialogField == 3, mouse);

	DrawUiTextFitted("Phím Tab: Chuyển ô  •  Enter: Lưu  •  Esc: Đóng", dialog.x + 30, dialog.y + 375, 460, 12, muted);

	drawButton({dialog.x + 30, dialog.y + 402, 220, 40}, "THÊM NGUYÊN LIỆU", mouse, true, green);
	drawButton({dialog.x + 270, dialog.y + 402, 220, 40}, "HỦY BỎ", mouse, true, Color{150, 160, 152, 255});
	endDialogTransition();
}

void ManagementUI::drawOpeningHoursDialog(Vector2 mouse, const Employee& currentUser) {
	if (!isHoursDialogOpen || branches.empty()) return;

	bool isChainMgr = currentUser.canManageAllBranches();
	Rectangle dialog = {380, 155, 520, 420};
	beginDialogTransition(dialog);
	DrawRectangleRounded(dialog, 0.05f, 8, panel);
	DrawRectangleRoundedLines(dialog, 0.05f, 8, green);

	DrawUiTextFitted("CẤU HÌNH GIỜ MỞ CỬA - ĐÓNG CỬA", dialog.x + 30, dialog.y + 22, 460, 19, darkGreen);
	const char* roleNote = isChainMgr
		? "Giám đốc chuỗi: được phép chọn và chỉnh sửa giờ hoạt động cho mọi chi nhánh"
		: "Quản lý chi nhánh: chỉ được phép chỉnh sửa giờ hoạt động cho chi nhánh trực thuộc";
	DrawUiTextFitted(roleNote, dialog.x + 30, dialog.y + 48, 460, 12, muted);

	int bIdx = clampVal(hoursDialogBranchIdx, 0, branches.size() - 1);
	DrawUiText("Chi nhánh áp dụng:", dialog.x + 30, dialog.y + 78, 13, darkGreen);

	if (isChainMgr) {
		const int visBr = 3;
		int maxScroll = maxVal(0, branches.size() - visBr);
		int scroll = clampVal(hoursBranchScroll, 0, maxScroll);
		float bx = dialog.x + 30.0f;
		if (branches.size() > visBr) {
			Anim::ArrowButton({bx, dialog.y + 102, 26, 32}, Anim::ArrowDir::Left, mouse, scroll > 0, darkGreen);
			bx += 32.0f;
		}
		int shown = minVal(branches.size() - scroll, visBr);
		float pillW = branches.size() > visBr ? 126.0f : 148.0f;
		for (int i = 0; i < shown; ++i) {
			int idx = scroll + i;
			Rectangle bp = {bx + i * (pillW + 8.0f), dialog.y + 102, pillW, 32};
			drawPill(bp, (branches[idx].getId() + " - " + branches[idx].getName()).c_str(), mouse, idx == bIdx, 11.5f);
		}
		if (branches.size() > visBr) {
			Anim::ArrowButton({bx + shown * (pillW + 8.0f), dialog.y + 102, 26, 32}, Anim::ArrowDir::Right, mouse, scroll < maxScroll, darkGreen);
		}
	} else {
		Rectangle lockedBox = {dialog.x + 30, dialog.y + 102, 460, 34};
		DrawRectangleRounded(lockedBox, 0.2f, 4, Color{236, 243, 238, 255});
		String lockedLabel = branches[bIdx].getName() + " (" + branches[bIdx].getId() + ")  •  Chi nhánh của bạn";
		DrawUiTextInRect(lockedLabel.c_str(), lockedBox, 13, green, -1, 12.0f);
	}

	DrawUiText("Giờ mở cửa (HH:MM):", dialog.x + 30, dialog.y + 152, 13, darkGreen);
	Rectangle openBox = {dialog.x + 30, dialog.y + 176, 220, 38};
	DrawUiInputBox(openBox, openTimeInput, "08:00", hoursDialogField == 0, mouse);

	DrawUiText("Giờ đóng cửa (HH:MM):", dialog.x + 270, dialog.y + 152, 13, darkGreen);
	Rectangle closeBox = {dialog.x + 270, dialog.y + 176, 220, 38};
	DrawUiInputBox(closeBox, closeTimeInput, "22:00", hoursDialogField == 1, mouse);

	DrawUiText("Khung giờ mẫu nhanh:", dialog.x + 30, dialog.y + 230, 12, muted);
	const char* presetLabels[] = {"06:30 - 22:00", "07:00 - 22:30", "08:00 - 23:00"};
	const char* presetOpen[] = {"06:30", "07:00", "08:00"};
	const char* presetClose[] = {"22:00", "22:30", "23:00"};
	for (int p = 0; p < 3; ++p) {
		Rectangle pRec = {dialog.x + 30 + p * 156.0f, dialog.y + 252, 148, 32};
		bool match = (openTimeInput == presetOpen[p] && closeTimeInput == presetClose[p]);
		drawPill(pRec, presetLabels[p], mouse, match, 12.0f);
	}

	DrawUiTextFitted("Định dạng 24h (00:00 - 23:59), giờ mở cửa phải trước giờ đóng cửa. Tab: Chuyển ô  •  Enter: Lưu",
		dialog.x + 30, dialog.y + 304, 460, 12, muted);

	drawButton({dialog.x + 30, dialog.y + 350, 220, 42}, "LƯU GIỜ HOẠT ĐỘNG", mouse, true, green);
	drawButton({dialog.x + 270, dialog.y + 350, 220, 42}, "HUỶ BỎ", mouse, true, Color{150, 160, 152, 255});
	endDialogTransition();
}

void ManagementUI::drawInventoryTab(Vector2 mouse, Vector2 rawMouse, Employee& currentUser) {
	drawManagementHeader("Quản lý Kho & Thực đơn", "Quản lý thực đơn toàn chuỗi, tồn kho nguyên liệu và giờ mở cửa từng chi nhánh");

	Rectangle tabMenuRec = {245, 154, 210, 34};
	Rectangle tabStockRec = {465, 154, 220, 34};
	drawPill(tabMenuRec, "THỰC ĐƠN MÓN ĂN", mouse, managementSubTab == 0);
	drawPill(tabStockRec, "KHO & GIỜ MỞ CỬA", mouse, managementSubTab == 1);
	{
		Rectangle target = managementSubTab == 0 ? tabMenuRec : tabStockRec;
		static float indX = -1.0f, indW = 0.0f;
		if (indX < 0.0f) { indX = target.x; indW = target.width; }
		indX = Anim::Smooth(indX, target.x + 20.0f, 16.0f);
		indW = Anim::Smooth(indW, target.width - 40.0f, 16.0f);
		DrawRectangleRounded({indX, target.y + target.height + 3.0f, indW, 3.0f}, 1.0f, 4, Color{248, 218, 154, 255});
	}

	if (managementSubTab == 0) {
		drawMenuTab(mouse, rawMouse, currentUser);
		return;
	}

	bool isChainMgr = currentUser.canManageAllBranches();
	bool canAdjustStock = currentUser.canManageBranches();

	Rectangle ingSearchBox = {698, 154, isChainMgr ? 306.0f : 547.0f, 34};
	DrawUiSearchBox(ingSearchBox, ingredientSearch, "Tìm tên, mã nguyên liệu...", isIngSearchFocused, rawMouse);

	if (isChainMgr) {
		drawButton({1015, 154, 230, 34}, "+ THÊM LOẠI NGUYÊN LIỆU", mouse, true, green);
	}

	if (!isChainMgr) {
		for (int i = 0; i < branches.size(); ++i) {
			if (branches[i].getId() == currentUser.getBranchId()) {
				selectedInventoryBranch = i;
				break;
			}
		}
	} else {
		selectedInventoryBranch = clampVal(selectedInventoryBranch, 0, maxVal(0, branches.size() - 1));
	}

	int branchCardY = 198;
	if (isChainMgr && !branches.empty()) {
		DrawUiText("Chi nhánh:", 245, 203, 13, darkGreen);
		const int maxVisBranches = 4;
		int totalBr = branches.size();
		invBranchScrollOffset = clampVal(invBranchScrollOffset, 0, maxVal(0, totalBr - maxVisBranches));

		float startX = 325.0f;
		if (totalBr > maxVisBranches) {
			Anim::ArrowButton({325, 198, 28, 28}, Anim::ArrowDir::Left, mouse, invBranchScrollOffset > 0, darkGreen);
			startX = 360.0f;
		}
		int shown = minVal(totalBr - invBranchScrollOffset, maxVisBranches);
		for (int b = 0; b < shown; ++b) {
			int bIdx = invBranchScrollOffset + b;
			Rectangle bPill = {startX + b * 204.0f, 198.0f, 196.0f, 28.0f};
			drawPill(bPill, branches[bIdx].getName().c_str(), mouse, selectedInventoryBranch == bIdx, 12.0f);
		}
		if (totalBr > maxVisBranches) {
			Anim::ArrowButton({startX + shown * 204.0f, 198, 28, 28}, Anim::ArrowDir::Right, mouse, invBranchScrollOffset < totalBr - maxVisBranches, darkGreen);
		}
		branchCardY = 234;
	}

	if (branches.empty()) return;
	Branch& activeBranch = branches[selectedInventoryBranch];
	bool canEditBranchHours = isChainMgr ||
		(currentUser.canManageBranches() && activeBranch.getId() == currentUser.getBranchId());

	Vector<int> filteredIngIndices = buildFilteredIngredientIndices();

	Rectangle bInfoCard = {245, static_cast<float>(branchCardY), 1000, 52};
	DrawRectangleRounded(bInfoCard, 0.1f, 4, panel);
	DrawRectangleRoundedLines(bInfoCard, 0.1f, 4, Color{220, 228, 221, 255});

	String bHeader = activeBranch.getName() + " (" + activeBranch.getId() + ")  •  Giờ mở cửa: " +
		activeBranch.getOpeningHours().getOpenTime() + " - " + activeBranch.getOpeningHours().getCloseTime() +
		"  •  Nguyên liệu: " + toString(filteredIngIndices.size()) + "/" + toString(ingredientTypes.size());
	DrawUiTextFitted(bHeader.c_str(), 265, branchCardY + 17, canEditBranchHours ? 755.0f : 960.0f, 14, darkGreen);

	if (canEditBranchHours) {
		drawButton({1035, static_cast<float>(branchCardY + 10), 194, 32}, "SỬA GIỜ MỞ CỬA", mouse, true, amber);
	}

	int tableHeaderY = branchCardY + 62;
	int visibleIngRows = isChainMgr ? 6 : 7;
	int totalIng = filteredIngIndices.size();
	int maxIngScroll = maxVal(0, totalIng - visibleIngRows);
	ingredientScrollOffset = clampVal(ingredientScrollOffset, 0, maxIngScroll);

	DrawRectangle(245, tableHeaderY, 985, 34, Color{232, 238, 233, 255});
	DrawUiText("MÃ NL", 265, tableHeaderY + 9, 12, darkGreen);
	DrawUiText("TÊN NGUYÊN LIỆU", 380, tableHeaderY + 9, 12, darkGreen);
	DrawUiText("ĐƠN VỊ", 630, tableHeaderY + 9, 12, darkGreen);
	DrawUiText("TỒN KHO HIỆN TẠI", 740, tableHeaderY + 9, 12, darkGreen);
	DrawUiText("NHẬP / XUẤT KHO", 925, tableHeaderY + 9, 12, darkGreen);
	if (isChainMgr) {
		DrawUiText("XOÁ LOẠI", 1135, tableHeaderY + 9, 12, darkGreen);
	}

	if (filteredIngIndices.empty()) {
		DrawRectangle(245, tableHeaderY + 38, 985, 76, panel);
		DrawRectangleLines(245, tableHeaderY + 38, 985, 76, Color{232, 236, 232, 255});
		DrawUiTextCenterFitted("Không tìm thấy nguyên liệu phù hợp với từ khoá tìm kiếm.", 737, tableHeaderY + 68, 900, 13, muted);
	}

	int rowY = tableHeaderY + 38;
	for (int r = 0; r < visibleIngRows; ++r) {
		int fPos = ingredientScrollOffset + r;
		if (fPos >= totalIng) break;
		int idx = filteredIngIndices[fPos];
		const IngredientType& ing = ingredientTypes[idx];
		int currentQty = activeBranch.getStock(ing.id);

		Rectangle rowRec = {245, static_cast<float>(rowY), 985, 46};
		DrawRectangleRec(rowRec, (fPos % 2 == 0) ? panel : panelAlt);
		DrawRectangleLines(245, rowY, 985, 46, Color{232, 236, 232, 255});

		Rectangle idBadge = {262, static_cast<float>(rowY + 10), 95, 26};
		DrawRectangleRounded(idBadge, 0.2f, 4, Color{238, 243, 240, 255});
		DrawUiTextInRect(ing.id.c_str(), idBadge, 12, darkGreen, 0, 4.0f);

		DrawUiTextFitted(ing.name.c_str(), 380, rowY + 15, 235, 14, Color{45, 56, 50, 255});
		DrawUiTextFitted(ing.unit.c_str(), 630, rowY + 15, 90, 13, muted);

		String stockStr = toString(currentQty) + " " + ing.unit;
		DrawUiTextFitted(stockStr.c_str(), 740, rowY + 15, 160, 14, currentQty > 10 ? green : amber);

		if (canAdjustStock) {
			drawButton({915, static_cast<float>(rowY + 8), 90, 30}, "+10", mouse, true, green);
			drawButton({1015, static_cast<float>(rowY + 8), 90, 30}, "-5", mouse, currentQty >= 5, amber);
		} else {
			DrawUiText("Chỉ xem", 950, rowY + 15, 13, muted);
		}

		if (isChainMgr) {
			drawButton({1125, static_cast<float>(rowY + 8), 88, 30}, "Xoá loại", mouse, ingredientTypes.size() > 1, danger);
		}

		rowY += 48;
	}

	DrawVerticalScrollbar({1236, static_cast<float>(tableHeaderY + 38), 8, static_cast<float>(visibleIngRows * 48 - 2)},
		totalIng, visibleIngRows, ingredientScrollOffset);

	if (!isChainMgr) {
		const char* hint = canAdjustStock
			? "Quyền Quản lý chi nhánh: được nhập/xuất kho & sửa giờ mở cửa chi nhánh mình. Thêm/xoá loại nguyên liệu thuộc Giám đốc chuỗi."
			: "Quyền Nhân viên: xem thực đơn, giờ hoạt động và tồn kho chi nhánh trực thuộc.";
		DrawUiTextFitted(hint, 245, 672, 995, 12, muted);
	}
}

void ManagementUI::drawScheduleTab(Vector2 mouse, Employee& currentUser) {
	drawManagementHeader("Lịch làm việc & Phân ca", "Tạo ca làm việc mở, đăng ký / huỷ đăng ký ca trực và giám sát độ phủ nhân sự");

	bool isChainMgr = currentUser.canManageAllBranches();
	bool canManage = currentUser.canManageBranches();

	if (canManage) {
		drawButton({245, 160, 118, 36}, "+ TẠO CA", mouse, true, green);

		Rectangle dBox = {371, 160, 142, 36};
		Rectangle sBox = {521, 160, 108, 36};
		Rectangle eBox = {637, 160, 108, 36};
		DrawUiInputBox(dBox, String("Ngày: ") + dateInput, "YYYY-MM-DD", focusedField == 0, mouse);
		DrawUiInputBox(sBox, String("Vào: ") + startInput, "HH:MM", focusedField == 1, mouse);
		DrawUiInputBox(eBox, String("Ra: ") + endInput, "HH:MM", focusedField == 2, mouse);

		// Bộ chọn số lượng nhân viên yêu cầu cho ca (1..10)
		Rectangle reqMinus = {753, 160, 26, 36};
		Rectangle reqBadge = {781, 160, 52, 36};
		Rectangle reqPlus = {835, 160, 26, 36};
		drawButton(reqMinus, "-", mouse, requiredStaffInput > 1, Color{120, 132, 125, 255});
		DrawRectangleRounded(reqBadge, 0.2f, 4, panel);
		DrawRectangleRoundedLines(reqBadge, 0.2f, 4, Color{205, 214, 206, 255});
		DrawUiTextInRect((toString(requiredStaffInput) + " NV").c_str(), reqBadge, 12, darkGreen, 0, 2.0f);
		drawButton(reqPlus, "+", mouse, requiredStaffInput < 10, Color{120, 132, 125, 255});

		if (isChainMgr && !branches.empty()) {
			scheduleBranchIndex = clampVal(scheduleBranchIndex, 0, branches.size() - 1);
			String brLabel = String("CN: ") + branches[scheduleBranchIndex].getId();
			drawButton({869, 160, 102, 36}, brLabel.c_str(), mouse, true, amber);
			drawButton({979, 160, 266, 36}, "KIỂM TRA ĐỘ PHỦ TOÀN CHUỖI", mouse, true, darkGreen);
		} else {
			String checkLabel = String("KIỂM TRA ĐỘ PHỦ (") + currentUser.getBranchId() + ")";
			drawButton({869, 160, 260, 36}, checkLabel.c_str(), mouse, true, darkGreen);
		}
	} else {
		Rectangle empBanner = {245, 160, 1000, 36};
		DrawRectangleRounded(empBanner, 0.2f, 4, Color{236, 243, 238, 255});
		String bannerTxt = String("Chi nhánh trực thuộc: ") + currentUser.getBranchId() +
			"  •  Nhấp 'Đăng ký' trên các ca còn trống bên dưới để nhận lịch trực, hoặc 'Huỷ ĐK' trước khi chấm công.";
		DrawUiTextInRect(bannerTxt.c_str(), empBanner, 12.5f, darkGreen, -1, 14.0f);
	}

	Vector<Schedule*> visibleSchedules = buildVisibleSchedules(currentUser);
	const int maxVisibleShifts = 5;
	int totalShifts = visibleSchedules.size();
	int maxShiftScroll = maxVal(0, totalShifts - maxVisibleShifts);
	scheduleScrollOffset = clampVal(scheduleScrollOffset, 0, maxShiftScroll);

	if (isChainMgr && !branches.empty()) {
		DrawUiText("Lọc CN:", 245, 211, 12, muted);
		drawPill({300, 205, 92, 28}, "Tất cả", mouse, scheduleFilterBranch == -1, 12.0f);
		const int maxVisBr = 4;
		int maxScroll = maxVal(0, branches.size() - maxVisBr);
		scheduleFilterScroll = clampVal(scheduleFilterScroll, 0, maxScroll);
		float startX = 400.0f;
		if (branches.size() > maxVisBr) {
			Anim::ArrowButton({400, 205, 26, 28}, Anim::ArrowDir::Left, mouse, scheduleFilterScroll > 0, darkGreen);
			startX = 432.0f;
		}
		int shown = minVal(branches.size() - scheduleFilterScroll, maxVisBr);
		for (int b = 0; b < shown; ++b) {
			int bIdx = scheduleFilterScroll + b;
			drawPill({startX + b * 96.0f, 205, 88, 28}, branches[bIdx].getId().c_str(), mouse, scheduleFilterBranch == bIdx, 12.0f);
		}
		if (branches.size() > maxVisBr) {
			Anim::ArrowButton({startX + shown * 96.0f, 205, 26, 28}, Anim::ArrowDir::Right, mouse, scheduleFilterScroll < maxScroll, darkGreen);
		}
	} else {
		String listTitle = String("DANH SÁCH CA LÀM VIỆC TẠI ") + currentUser.getBranchId() + " (" + toString(totalShifts) + " ca)";
		DrawUiTextFitted(listTitle.c_str(), 245, 212, 620, 13, darkGreen);
	}

	int y = 244;
	if (visibleSchedules.empty()) {
		DrawRectangleRounded({245, static_cast<float>(y), 630, 90}, 0.08f, 4, panel);
		DrawRectangleRoundedLines({245, static_cast<float>(y), 630, 90}, 0.08f, 4, Color{225, 233, 226, 255});
		DrawUiTextCenterFitted("Chưa có ca làm việc nào cho phạm vi đã chọn.", 560, y + 36, 580, 13, muted);
	}

	for (int r = 0; r < maxVisibleShifts; ++r) {
		int idx = scheduleScrollOffset + r;
		if (idx >= totalShifts) break;
		const Schedule* schedule = visibleSchedules[idx];
		bool alreadyJoined = schedule->hasEmployee(currentUser.getId());
		bool canDeleteShift = isChainMgr || (canManage && schedule->getBranchId() == currentUser.getBranchId());

		DrawRectangleRounded({245, static_cast<float>(y), 630, 78}, 0.08f, 4, panel);
		DrawRectangleRoundedLines({245, static_cast<float>(y), 630, 78}, 0.08f, 4,
			alreadyJoined ? green : Color{225, 233, 226, 255});

		char details[220];
		std::snprintf(details, sizeof(details), "Mã ca: %s  |  Ngày: %s  |  %s - %s  |  CN: %s",
			schedule->getId().c_str(), schedule->getDate().c_str(),
			schedule->getStartTime().c_str(), schedule->getEndTime().c_str(),
			schedule->getBranchId().c_str());
		DrawUiTextFitted(details, 262, y + 10, 385, 13, darkGreen);

		bool covered = schedule->hasCoverage();
		std::snprintf(details, sizeof(details), "Độ phủ: %d/%d NV (%s)",
			schedule->getAssignedEmployeeCount(), schedule->getRequiredEmployees(),
			covered ? "Đã đủ người" : "Đang thiếu người");
		DrawUiTextFitted(details, 262, y + 32, 385, 12.5f, covered ? green : amber);

		String staffList = String("Đã ĐK: ") + formatAssignedStaffSummary(*schedule);
		DrawUiTextFitted(staffList.c_str(), 262, y + 53, 385, 11.5f, muted);

		if (!isChainMgr) {
			if (alreadyJoined) {
				drawButton({655, static_cast<float>(y + 23), 96, 32}, "Huỷ ĐK", mouse, true, amber);
			} else if (schedule->isOpenShift() && !covered) {
				drawButton({655, static_cast<float>(y + 23), 96, 32}, "Đăng ký", mouse, true, green);
			} else {
				Rectangle fullBadge = {655, static_cast<float>(y + 23), 96, 32};
				DrawRectangleRounded(fullBadge, 0.25f, 4, Color{235, 239, 236, 255});
				DrawUiTextInRect("Đã đủ NV", fullBadge, 11.5f, muted, 0, 4.0f);
			}
		}

		if (canDeleteShift) {
			drawButton({761, static_cast<float>(y + 23), 96, 32}, "Xoá ca", mouse, true, danger);
		}

		y += 86;
	}

	DrawVerticalScrollbar({880, 244, 7, static_cast<float>(maxVisibleShifts * 86 - 8)},
		totalShifts, maxVisibleShifts, scheduleScrollOffset);

	Rectangle rightPanel = {900, 244, 345, 430};
	DrawRectangleRounded(rightPanel, 0.06f, 4, panel);
	DrawRectangleRoundedLines(rightPanel, 0.06f, 4, Color{225, 233, 226, 255});

	String panelScope = isChainMgr ? String("GIÁM SÁT ĐỘ PHỦ (TOÀN CHUỖI)") : (String("GIÁM SÁT CA (") + currentUser.getBranchId() + ")");
	DrawUiTextFitted(panelScope.c_str(), rightPanel.x + 18, rightPanel.y + 16, 310, 14, darkGreen);
	DrawLine(static_cast<int>(rightPanel.x + 18), static_cast<int>(rightPanel.y + 42),
		static_cast<int>(rightPanel.x + rightPanel.width - 18), static_cast<int>(rightPanel.y + 42),
		Color{230, 236, 231, 255});

	Rectangle statusBadge = {rightPanel.x + 18, rightPanel.y + 54, rightPanel.width - 36, 38};
	if (isChainMgr) {
		int coveredCount = 0;
		const Vector<Schedule*>& allS = scheduleService.getSchedules();
		for (int i = 0; i < allS.size(); ++i) {
			if (allS[i] && allS[i]->hasCoverage()) ++coveredCount;
		}
		bool allOk = (coveredCount == allS.size());
		DrawRectangleRounded(statusBadge, 0.2f, 4, allOk ? Color{232, 245, 238, 255} : Color{252, 242, 230, 255});
		String chainStat = String("Ca đủ nhân sự: ") + toString(coveredCount) + "/" + toString(allS.size()) + " ca";
		DrawUiTextInRect(chainStat.c_str(), statusBadge, 13, allOk ? green : amber, 0, 8.0f);
	} else {
		int assignedCount = scheduleService.countAssignedShifts(currentUser, "", "");
		int minReq = currentUser.getMinimumShifts();
		bool minSatisfied = assignedCount >= minReq;
		DrawRectangleRounded(statusBadge, 0.2f, 4, minSatisfied ? Color{232, 245, 238, 255} : Color{252, 242, 230, 255});
		String quotaTxt = String("Ca của bạn: ") + toString(assignedCount) + "/" + toString(minReq) +
			(minSatisfied ? " ca (ĐẠT)" : " ca (CHƯA ĐẠT)");
		DrawUiTextInRect(quotaTxt.c_str(), statusBadge, 12.5f, minSatisfied ? green : amber, 0, 8.0f);
	}

	DrawUiText("Cảnh báo ca thiếu nhân sự:", rightPanel.x + 18, rightPanel.y + 106, 13, muted);
	float alertY = rightPanel.y + 132;
	const Vector<String>& alerts = shiftManager.getAlerts();
	if (alerts.empty()) {
		DrawUiTextWrapped("Các ca hiện tại đã đủ nhân sự hoặc chưa phát sinh cảnh báo thiếu người.",
			{rightPanel.x + 18, alertY, rightPanel.width - 36, 60}, 12, green);
	} else {
		for (int i = 0; i < alerts.size(); ++i) {
			if (alertY + 34 > rightPanel.y + rightPanel.height - 12) break;
			DrawUiTextWrapped(alerts[i].c_str(), {rightPanel.x + 18, alertY, rightPanel.width - 36, 36}, 12, amber);
			alertY += 38;
		}
	}
}

void ManagementUI::drawAttendanceTab(Vector2 mouse, Employee& currentUser) {
	drawManagementHeader("Điểm danh & Chấm công", "Check-in / Check-out theo ca trực đã đăng ký và tra cứu lịch sử chấm công");

	bool isChainMgr = currentUser.canManageAllBranches();
	bool canManage = currentUser.canManageBranches();

	// Giám đốc chuỗi mặc định xem Bảng chấm công toàn chuỗi; Quản lý có thể chuyển đổi Cá nhân / Chi nhánh
	int effectiveSubTab = canManage ? attendanceSubTab : 0;
	if (isChainMgr) effectiveSubTab = 1;

	if (canManage && !isChainMgr) {
		drawPill({245, 154, 215, 32}, "CHẤM CÔNG CÁ NHÂN", mouse, effectiveSubTab == 0, 12.5f);
		drawPill({470, 154, 275, 32}, (String("BẢNG CHẤM CÔNG ") + currentUser.getBranchId()).c_str(), mouse, effectiveSubTab == 1, 12.5f);
	}

	if (effectiveSubTab == 1) {
		int headerBarY = isChainMgr ? 156 : 198;
		if (isChainMgr && !branches.empty()) {
			DrawUiText("Lọc chi nhánh:", 245, 162, 13, darkGreen);
			drawPill({350, 156, 100, 28}, "Tất cả CN", mouse, attendanceBranchFilter == -1, 12.0f);
			const int maxVisBr = 4;
			int maxScroll = maxVal(0, branches.size() - maxVisBr);
			attendanceBranchScroll = clampVal(attendanceBranchScroll, 0, maxScroll);
			float startX = 460.0f;
			if (branches.size() > maxVisBr) {
				Anim::ArrowButton({460, 156, 26, 28}, Anim::ArrowDir::Left, mouse, attendanceBranchScroll > 0, darkGreen);
				startX = 492.0f;
			}
			int shown = minVal(branches.size() - attendanceBranchScroll, maxVisBr);
			for (int b = 0; b < shown; ++b) {
				int bIdx = attendanceBranchScroll + b;
				drawPill({startX + b * 175.0f, 156, 167, 28}, branches[bIdx].getName().c_str(), mouse, attendanceBranchFilter == bIdx, 11.5f);
			}
			if (branches.size() > maxVisBr) {
				Anim::ArrowButton({startX + shown * 175.0f, 156, 26, 28}, Anim::ArrowDir::Right, mouse, attendanceBranchScroll < maxScroll, darkGreen);
			}
			headerBarY = 198;
		}

		String targetBranchId;
		if (!isChainMgr) {
			targetBranchId = currentUser.getBranchId();
		} else if (attendanceBranchFilter >= 0 && attendanceBranchFilter < branches.size()) {
			targetBranchId = branches[attendanceBranchFilter].getId();
		}

		Vector<StaffAttendanceRow> allRows;
		for (int e = 0; e < employees.size(); ++e) {
			const Employee* emp = employees[e];
			if (!emp) continue;
			if (!targetBranchId.empty() && emp->getBranchId() != targetBranchId) continue;
			const Timekeeping* tk = findTimekeeping(emp->getId());
			if (!tk) continue;
			const Vector<AttendanceRecord>& recs = tk->getRecords();
			for (int r = recs.size() - 1; r >= 0; --r) {
				allRows.push_back(StaffAttendanceRow{emp->getId(), emp->getName(), emp->getBranchId(), recs[r]});
			}
		}

		DrawUiText((String("TỔNG HỢP LỊCH SỬ CHẤM CÔNG NHÂN SỰ (") + toString(allRows.size()) + " lượt)").c_str(),
			245, headerBarY, 13, darkGreen);

		int tableY = headerBarY + 26;
		const int visRows = 9;
		int maxScroll = maxVal(0, allRows.size() - visRows);
		staffAttendanceScroll = clampVal(staffAttendanceScroll, 0, maxScroll);

		DrawRectangle(245, tableY, 985, 34, Color{232, 238, 233, 255});
		DrawUiText("NHÂN VIÊN", 262, tableY + 9, 12, darkGreen);
		DrawUiText("CHI NHÁNH", 495, tableY + 9, 12, darkGreen);
		DrawUiText("CA TRỰC", 595, tableY + 9, 12, darkGreen);
		DrawUiText("GIỜ VÀO CA", 695, tableY + 9, 12, darkGreen);
		DrawUiText("GIỜ RA CA", 885, tableY + 9, 12, darkGreen);
		DrawUiText("TRẠNG THÁI", 1080, tableY + 9, 12, darkGreen);

		if (allRows.empty()) {
			DrawRectangle(245, tableY + 38, 985, 76, panel);
			DrawRectangleLines(245, tableY + 38, 985, 76, Color{225, 233, 226, 255});
			DrawUiTextCenterFitted("Chưa có dữ liệu chấm công nào của nhân sự trong phạm vi này.", 737, tableY + 68, 880, 13, muted);
		}

		int rowY = tableY + 38;
		for (int r = 0; r < visRows; ++r) {
			int idx = staffAttendanceScroll + r;
			if (idx >= allRows.size()) break;
			const StaffAttendanceRow& item = allRows[idx];
			bool completed = !item.record.checkOut.empty();

			DrawRectangle(245, rowY, 985, 40, (idx % 2 == 0) ? panel : panelAlt);
			DrawRectangleLines(245, rowY, 985, 40, Color{225, 233, 226, 255});

			DrawUiTextFitted((item.empName + " (" + item.empId + ")").c_str(), 262, rowY + 12, 220, 12.5f, darkGreen);
			DrawUiTextFitted(item.branchId.c_str(), 495, rowY + 12, 85, 12.5f, muted);
			DrawUiTextFitted(item.record.scheduleId.c_str(), 595, rowY + 12, 90, 12.5f, darkGreen);
			DrawUiTextFitted(item.record.checkIn.empty() ? "---" : item.record.checkIn.c_str(), 695, rowY + 12, 180, 12.5f, darkGreen);
			DrawUiTextFitted(completed ? item.record.checkOut.c_str() : "Đang trong ca...", 885, rowY + 12, 180, 12.5f, completed ? darkGreen : amber);
			DrawUiTextFitted(completed ? "Hoàn tất ca trực" : "Đang làm việc", 1080, rowY + 12, 140, 12.5f, completed ? green : amber);
			rowY += 42;
		}
		DrawVerticalScrollbar({1236, static_cast<float>(tableY + 38), 8, static_cast<float>(visRows * 42 - 2)},
			allRows.size(), visRows, staffAttendanceScroll);
		return;
	}

	// Chế độ Chấm công Cá nhân (Employee & Manager)
	int baseY = canManage ? 196 : 158;
	Timekeeping* records = getOrCreateTimekeeping(currentUser.getId());
	String activeShiftId = records ? records->getActiveShiftId() : String();
	Vector<Schedule*> myShifts = buildUserAssignedSchedules(currentUser);

	if (!activeShiftId.empty()) {
		for (int i = 0; i < myShifts.size(); ++i) {
			if (myShifts[i]->getId() == activeShiftId) {
				selectedCheckInShiftIdx = i;
				break;
			}
		}
	} else {
		selectedCheckInShiftIdx = clampVal(selectedCheckInShiftIdx, 0, maxVal(0, myShifts.size() - 1));
	}

	DrawUiText("Chọn ca đã đăng ký:", 245, baseY + 6, 13, darkGreen);
	if (myShifts.empty()) {
		Rectangle warnBox = {395, static_cast<float>(baseY), 850, 32};
		DrawRectangleRounded(warnBox, 0.2f, 4, Color{252, 243, 228, 255});
		DrawUiTextInRect("Bạn chưa đăng ký ca nào! Vui lòng mở tab 'Lịch làm & Phân ca' để đăng ký ca trước khi chấm công.",
			warnBox, 12, amber, -1, 12.0f);
	} else {
		const int maxPills = 3;
		int maxScroll = maxVal(0, myShifts.size() - maxPills);
		myShiftPillScroll = clampVal(myShiftPillScroll, 0, maxScroll);
		float px = 395.0f;
		if (myShifts.size() > maxPills) {
			Anim::ArrowButton({px, static_cast<float>(baseY), 28, 32}, Anim::ArrowDir::Left, mouse, myShiftPillScroll > 0, darkGreen);
			px += 34.0f;
		}
		int shown = minVal(myShifts.size() - myShiftPillScroll, maxPills);
		for (int i = 0; i < shown; ++i) {
			int sIdx = myShiftPillScroll + i;
			const Schedule* s = myShifts[sIdx];
			String label = s->getId() + " (" + s->getDate() + " " + s->getStartTime() + "-" + s->getEndTime() + ")";
			drawPill({px + i * 256.0f, static_cast<float>(baseY), 248, 32}, label.c_str(), mouse, selectedCheckInShiftIdx == sIdx, 11.5f);
		}
		if (myShifts.size() > maxPills) {
			Anim::ArrowButton({px + shown * 256.0f, static_cast<float>(baseY), 28, 32}, Anim::ArrowDir::Right, mouse, myShiftPillScroll < maxScroll, darkGreen);
		}
	}

	int btnY = baseY + 42;
	bool canCheckIn = !myShifts.empty() && activeShiftId.empty();
	bool canCheckOut = !activeShiftId.empty();
	drawButton({245, static_cast<float>(btnY), 195, 38}, "VÀO CA (CHECK-IN)", mouse, canCheckIn, green);
	drawButton({452, static_cast<float>(btnY), 195, 38}, "RA CA (CHECK-OUT)", mouse, canCheckOut, amber);

	String statusLine = !activeShiftId.empty()
		? (String("Đang trực ca: ") + activeShiftId + " (Nhấn 'RA CA' khi kết thúc ca)")
		: (String("Nhân sự: ") + currentUser.getName() + " (" + currentUser.getId() + ")  •  CN: " + currentUser.getBranchId());
	DrawUiTextFitted(statusLine.c_str(), 665, btnY + 11, 580, 13, !activeShiftId.empty() ? amber : darkGreen);

	int totalRecs = records ? records->getRecords().size() : 0;
	const int visibleRows = canManage ? 7 : 8;
	int maxScroll = maxVal(0, totalRecs - visibleRows);
	attendanceScrollOffset = clampVal(attendanceScrollOffset, 0, maxScroll);

	int listTitleY = btnY + 50;
	DrawUiText((String("LỊCH SỬ ĐIỂM DANH CÁ NHÂN (") + toString(totalRecs) + " lượt)").c_str(), 245, listTitleY, 13, muted);

	int tableY = listTitleY + 24;
	DrawRectangle(245, tableY, 985, 34, Color{232, 238, 233, 255});
	DrawUiText("MÃ CA TRỰC", 265, tableY + 9, 12, darkGreen);
	DrawUiText("THỜI GIAN VÀO CA", 430, tableY + 9, 12, darkGreen);
	DrawUiText("THỜI GIAN RA CA", 690, tableY + 9, 12, darkGreen);
	DrawUiText("TRẠNG THÁI", 960, tableY + 9, 12, darkGreen);

	int y = tableY + 38;
	if (records && totalRecs > 0) {
		const Vector<AttendanceRecord>& recList = records->getRecords();
		for (int r = 0; r < visibleRows; ++r) {
			// Hiển thị bản ghi mới nhất lên đầu
			int revPos = attendanceScrollOffset + r;
			if (revPos >= totalRecs) break;
			int idx = totalRecs - 1 - revPos;
			const AttendanceRecord& record = recList[idx];
			bool completed = !record.checkOut.empty();

			DrawRectangle(245, y, 985, 40, (revPos % 2 == 0) ? panel : panelAlt);
			DrawRectangleLines(245, y, 985, 40, Color{225, 233, 226, 255});

			DrawUiTextFitted(record.scheduleId.c_str(), 265, y + 11, 145, 13, darkGreen);
			DrawUiTextFitted(record.checkIn.empty() ? "---" : record.checkIn.c_str(), 430, y + 11, 240, 13, darkGreen);
			DrawUiTextFitted(completed ? record.checkOut.c_str() : "Đang trong ca...", 690, y + 11, 240, 13,
				completed ? darkGreen : amber);
			DrawUiTextFitted(completed ? "Hoàn tất ca trực" : "Đang trong ca trực", 960, y + 11, 250, 13,
				completed ? green : amber);
			y += 42;
		}
	} else {
		DrawRectangle(245, y, 985, 64, panel);
		DrawRectangleLines(245, y, 985, 64, Color{225, 233, 226, 255});
		DrawUiTextCenterFitted("Bạn chưa có lượt chấm công nào.", 737, y + 24, 800, 13, muted);
	}

	DrawVerticalScrollbar({1236, static_cast<float>(tableY + 38), 8, static_cast<float>(visibleRows * 42 - 2)},
		totalRecs, visibleRows, attendanceScrollOffset);
}

bool ManagementUI::submitMenuDialog(const Employee& currentUser) {
	if (!currentUser.canManageAllBranches()) {
		isMenuDialogOpen = false;
		message = "Bạn không có quyền chỉnh sửa thực đơn toàn chuỗi!";
		return true;
	}
	String trimmedCode = SearchUtils::trimWhitespace(menuCodeInput);
	String trimmedName = SearchUtils::trimWhitespace(menuNameInput);
	if (trimmedCode.empty() || trimmedName.empty() || menuPriceInput.empty()) {
		message = "Vui lòng nhập đầy đủ Mã món, Tên món và Đơn giá!";
		return true;
	}
	int price = 0;
	if (!menuPriceInput.tryParseInt(price) || price <= 0) {
		message = "Đơn giá không hợp lệ! Vui lòng nhập số nguyên lớn hơn 0.";
		return true;
	}

	Color col = {235, 142, 72, 255};
	if (menuCategoryInput == "Món chính") col = {210, 92, 68, 255};
	else if (menuCategoryInput == "Đồ uống") col = {82, 150, 128, 255};
	else if (menuCategoryInput == "Tráng miệng") col = {192, 122, 155, 255};

	if (menuDialogMode == 0) {
		for (int i = 0; i < products.size(); ++i) {
			if (products[i].code == trimmedCode) {
				message = String("Mã món ") + trimmedCode + " đã tồn tại! Vui lòng chọn mã khác.";
				return true;
			}
		}
		Product newProd(trimmedCode, trimmedName, menuCategoryInput, price, col);
		products.push_back(newProd);
		menuLookup.addItem(MenuItem(trimmedCode, trimmedName, static_cast<float>(price)));
		menuScrollOffset = maxVal(0, buildFilteredMenuIndices().size() - 8);
		message = String("Đã thêm món mới thành công: ") + trimmedName + " (" + trimmedCode + ")";
	} else if (menuDialogMode == 1 && editingProductIndex >= 0 && editingProductIndex < products.size()) {
		for (int i = 0; i < products.size(); ++i) {
			if (i != editingProductIndex && products[i].code == trimmedCode) {
				message = String("Mã món ") + trimmedCode + " đã trùng với món khác!";
				return true;
			}
		}
		String oldCode = products[editingProductIndex].code;
		if (oldCode != trimmedCode) {
			menuLookup.removeItem(oldCode);
		}
		products[editingProductIndex].code = trimmedCode;
		products[editingProductIndex].name = trimmedName;
		products[editingProductIndex].category = menuCategoryInput;
		products[editingProductIndex].price = price;
		products[editingProductIndex].color = col;
		menuLookup.addItem(MenuItem(trimmedCode, trimmedName, static_cast<float>(price)));
		message = String("Đã cập nhật món ăn: ") + trimmedName;
	}
	isMenuDialogOpen = false;
	return true;
}

bool ManagementUI::submitIngredientDialog(const Employee& currentUser) {
	if (!currentUser.canManageAllBranches()) {
		isIngredientDialogOpen = false;
		message = "Chỉ Giám đốc chuỗi mới có quyền thêm loại nguyên liệu mới!";
		return true;
	}
	String trimmedId = SearchUtils::trimWhitespace(ingIdInput).toUpper();
	String trimmedName = SearchUtils::trimWhitespace(ingNameInput);
	if (trimmedId.empty() || trimmedName.empty() || ingUnitInput.empty()) {
		message = "Vui lòng nhập đầy đủ Mã và Tên nguyên liệu!";
		return true;
	}
	for (int i = 0; i < ingredientTypes.size(); ++i) {
		if (ingredientTypes[i].id == trimmedId) {
			message = String("Mã nguyên liệu ") + trimmedId + " đã tồn tại!";
			return true;
		}
	}
	int initStock = maxVal(0, ingInitialStockInput.toInt(0));

	ingredientTypes.push_back(IngredientType(trimmedId, trimmedName, ingUnitInput));
	for (int i = 0; i < branches.size(); ++i) {
		if (initStock > 0) branches[i].addStock(trimmedId, initStock);
	}
	ingredientScrollOffset = maxVal(0, buildFilteredIngredientIndices().size() - 6);
	isIngredientDialogOpen = false;
	message = String("Đã thêm loại nguyên liệu mới: ") + trimmedName + " (" + trimmedId + ")";
	return true;
}

bool ManagementUI::submitOpeningHoursDialog(const Employee& currentUser) {
	if (!currentUser.canManageBranches() || branches.empty()) {
		isHoursDialogOpen = false;
		message = "Bạn không có quyền chỉnh sửa giờ mở cửa chi nhánh!";
		return true;
	}
	int bIdx = clampVal(hoursDialogBranchIdx, 0, branches.size() - 1);
	Branch& targetBranch = branches[bIdx];

	// Kiểm tra phân quyền nghiêm ngặt: Quản lý chi nhánh chỉ được sửa đúng chi nhánh trực thuộc
	if (!currentUser.canManageAllBranches() && targetBranch.getId() != currentUser.getBranchId()) {
		isHoursDialogOpen = false;
		message = "Không đủ quyền: Bạn chỉ được chỉnh sửa giờ mở cửa của chi nhánh mình!";
		return true;
	}

	String openStr = SearchUtils::trimWhitespace(openTimeInput);
	String closeStr = SearchUtils::trimWhitespace(closeTimeInput);
	if (!validTime(openStr) || !validTime(closeStr)) {
		message = "Định dạng giờ không hợp lệ! Vui lòng nhập theo dạng HH:MM (VD: 08:00 - 22:30).";
		return true;
	}
	if (openStr >= closeStr) {
		message = "Giờ mở cửa phải sớm hơn giờ đóng cửa!";
		return true;
	}

	targetBranch.setOpeningHours(openStr, closeStr);
	isHoursDialogOpen = false;
	message = String("Đã cập nhật giờ hoạt động ") + targetBranch.getName() + ": " + openStr + " - " + closeStr;
	return true;
}

void ManagementUI::updateScroll(Vector2 mouse, float wheelMove, int activeTab, Employee& currentUser) {
	if (std::fabs(wheelMove) < 0.01f || isDialogOpen()) return;
	int step = (wheelMove > 0) ? -1 : 1;

	if (activeTab == 3) {
		if (managementSubTab == 0) {
			int maxScroll = maxVal(0, buildFilteredMenuIndices().size() - 8);
			menuScrollOffset = clampVal(menuScrollOffset + step, 0, maxScroll);
		} else {
			bool isChainMgr = currentUser.canManageAllBranches();
			if (isChainMgr && CheckCollisionPointRec(mouse, {245, 194, 1000, 36})) {
				int maxBrScroll = maxVal(0, branches.size() - 4);
				invBranchScrollOffset = clampVal(invBranchScrollOffset + step, 0, maxBrScroll);
			} else {
				int visRows = isChainMgr ? 6 : 7;
				int maxIngScroll = maxVal(0, buildFilteredIngredientIndices().size() - visRows);
				ingredientScrollOffset = clampVal(ingredientScrollOffset + step, 0, maxIngScroll);
			}
		}
	} else if (activeTab == 4) {
		int maxScroll = maxVal(0, buildVisibleSchedules(currentUser).size() - 5);
		scheduleScrollOffset = clampVal(scheduleScrollOffset + step, 0, maxScroll);
	} else if (activeTab == 5) {
		bool isChainMgr = currentUser.canManageAllBranches();
		int effectiveSubTab = isChainMgr ? 1 : (currentUser.canManageBranches() ? attendanceSubTab : 0);
		if (effectiveSubTab == 1) {
			staffAttendanceScroll = maxVal(0, staffAttendanceScroll + step);
		} else {
			const Timekeeping* records = findTimekeeping(currentUser.getId());
			int total = records ? records->getRecords().size() : 0;
			int visRows = currentUser.canManageBranches() ? 7 : 8;
			int maxScroll = maxVal(0, total - visRows);
			attendanceScrollOffset = clampVal(attendanceScrollOffset + step, 0, maxScroll);
		}
	}
}

bool ManagementUI::updateInput(int key, int charPressed, int activeTab, Employee& currentUser) {
	if (isMenuDialogOpen) {
		if (key == KEY_ESCAPE) {
			isMenuDialogOpen = false;
			return false;
		}
		if (key == KEY_ENTER) {
			return submitMenuDialog(currentUser);
		}
		if (key == KEY_TAB) {
			menuDialogField = (menuDialogField == 0) ? 1 : (menuDialogField == 1 ? 3 : 0);
			return false;
		}

		String* target = nullptr;
		if (menuDialogField == 0) target = &menuCodeInput;
		else if (menuDialogField == 1) target = &menuNameInput;
		else if (menuDialogField == 3) target = &menuPriceInput;

		if (key == KEY_BACKSPACE && target && !target->empty()) {
			PopUtf8Char(*target);
			return false;
		}
		if (charPressed >= 32 && target) {
			if (menuDialogField == 3) {
				if (std::isdigit(charPressed) && target->size() < 10) {
					target->push_back(static_cast<char>(charPressed));
				}
			} else if (menuDialogField == 0) {
				if (std::isalnum(charPressed) && target->size() < 12) {
					target->push_back(static_cast<char>(std::toupper(charPressed)));
				}
			} else {
				AppendUtf8Codepoint(*target, charPressed, 36);
			}
		}
		return false;
	}

	if (isIngredientDialogOpen) {
		if (key == KEY_ESCAPE) {
			isIngredientDialogOpen = false;
			return false;
		}
		if (key == KEY_ENTER) {
			return submitIngredientDialog(currentUser);
		}
		if (key == KEY_TAB) {
			ingDialogField = (ingDialogField == 0) ? 1 : (ingDialogField == 1 ? 3 : 0);
			return false;
		}

		String* target = nullptr;
		if (ingDialogField == 0) target = &ingIdInput;
		else if (ingDialogField == 1) target = &ingNameInput;
		else if (ingDialogField == 3) target = &ingInitialStockInput;

		if (key == KEY_BACKSPACE && target && !target->empty()) {
			PopUtf8Char(*target);
			return false;
		}
		if (charPressed >= 32 && target) {
			if (ingDialogField == 3) {
				if (std::isdigit(charPressed) && target->size() < 8) {
					target->push_back(static_cast<char>(charPressed));
				}
			} else if (ingDialogField == 0) {
				if (std::isalnum(charPressed) && target->size() < 14) {
					target->push_back(static_cast<char>(std::toupper(charPressed)));
				}
			} else {
				AppendUtf8Codepoint(*target, charPressed, 36);
			}
		}
		return false;
	}

	if (isHoursDialogOpen) {
		if (key == KEY_ESCAPE) {
			isHoursDialogOpen = false;
			return false;
		}
		if (key == KEY_ENTER) {
			return submitOpeningHoursDialog(currentUser);
		}
		if (key == KEY_TAB) {
			hoursDialogField = (hoursDialogField + 1) % 2;
			return false;
		}
		String& target = (hoursDialogField == 0) ? openTimeInput : closeTimeInput;
		if (key == KEY_BACKSPACE && !target.empty()) {
			target.pop_back();
			return false;
		}
		if ((std::isdigit(charPressed) || charPressed == ':') && target.size() < 5) {
			target.push_back(static_cast<char>(charPressed));
		}
		return false;
	}

	if (activeTab == 3) {
		if (managementSubTab == 0 && isMenuSearchFocused) {
			if (key == KEY_ESCAPE) {
				if (!menuSearch.empty()) { menuSearch.clear(); menuScrollOffset = 0; }
				else isMenuSearchFocused = false;
				return false;
			}
			if (key == KEY_BACKSPACE && !menuSearch.empty()) {
				PopUtf8Char(menuSearch);
				menuScrollOffset = 0;
			}
			if (charPressed >= 32) {
				AppendUtf8Codepoint(menuSearch, charPressed, 36);
				menuScrollOffset = 0;
			}
			return false;
		}
		if (managementSubTab == 1 && isIngSearchFocused) {
			if (key == KEY_ESCAPE) {
				if (!ingredientSearch.empty()) { ingredientSearch.clear(); ingredientScrollOffset = 0; }
				else isIngSearchFocused = false;
				return false;
			}
			if (key == KEY_BACKSPACE && !ingredientSearch.empty()) {
				PopUtf8Char(ingredientSearch);
				ingredientScrollOffset = 0;
			}
			if (charPressed >= 32) {
				AppendUtf8Codepoint(ingredientSearch, charPressed, 36);
				ingredientScrollOffset = 0;
			}
			return false;
		}
		return false;
	}

	if (activeTab == 4 && focusedField >= 0 && currentUser.canManageBranches()) {
		if (key == KEY_ESCAPE) {
			focusedField = -1;
			return false;
		}
		String* target = focusedField == 0 ? &dateInput : focusedField == 1 ? &startInput : &endInput;
		if (key == KEY_BACKSPACE) {
			if (!target->empty()) PopUtf8Char(*target);
			return false;
		}
		if (key == KEY_TAB) {
			focusedField = (focusedField + 1) % 3;
			return false;
		}
		std::size_t maxLen = (focusedField == 0) ? 10 : 5;
		if ((std::isdigit(charPressed) || charPressed == '-' || charPressed == ':') && target->size() < maxLen) {
			target->push_back(static_cast<char>(charPressed));
		}
	}
	return false;
}

bool ManagementUI::handleClick(Vector2 mouse, int activeTab, Employee& currentUser) {
	if (activeTab == 3) {
		if (isMenuDialogOpen) {
			Rectangle dialog = {380, 135, 520, 460};
			if (!CheckCollisionPointRec(mouse, dialog)) {
				isMenuDialogOpen = false;
				return false;
			}
			if (CheckCollisionPointRec(mouse, {dialog.x + 30, dialog.y + 108, 460, 38})) menuDialogField = 0;
			if (CheckCollisionPointRec(mouse, {dialog.x + 30, dialog.y + 182, 460, 38})) menuDialogField = 1;

			const char* categories[] = {"Món chính", "Đồ uống", "Tráng miệng"};
			for (int c = 0; c < 3; ++c) {
				if (CheckCollisionPointRec(mouse, {dialog.x + 30 + c * 156.0f, dialog.y + 256, 146, 34})) {
					menuCategoryInput = categories[c];
				}
			}
			if (CheckCollisionPointRec(mouse, {dialog.x + 30, dialog.y + 328, 460, 38})) menuDialogField = 3;

			if (CheckCollisionPointRec(mouse, {dialog.x + 270, dialog.y + 402, 220, 40})) {
				isMenuDialogOpen = false;
				return false;
			}
			if (CheckCollisionPointRec(mouse, {dialog.x + 30, dialog.y + 402, 220, 40})) {
				return submitMenuDialog(currentUser);
			}
			return false;
		}

		if (isIngredientDialogOpen) {
			Rectangle dialog = {380, 135, 520, 460};
			if (!CheckCollisionPointRec(mouse, dialog)) {
				isIngredientDialogOpen = false;
				return false;
			}
			if (CheckCollisionPointRec(mouse, {dialog.x + 30, dialog.y + 108, 460, 38})) ingDialogField = 0;
			if (CheckCollisionPointRec(mouse, {dialog.x + 30, dialog.y + 182, 460, 38})) ingDialogField = 1;

			const char* units[] = {"kg", "lít", "hộp", "gói"};
			for (int u = 0; u < 4; ++u) {
				if (CheckCollisionPointRec(mouse, {dialog.x + 30 + u * 116.0f, dialog.y + 256, 108, 34})) {
					ingUnitInput = units[u];
				}
			}
			if (CheckCollisionPointRec(mouse, {dialog.x + 30, dialog.y + 328, 460, 38})) ingDialogField = 3;

			if (CheckCollisionPointRec(mouse, {dialog.x + 270, dialog.y + 402, 220, 40})) {
				isIngredientDialogOpen = false;
				return false;
			}
			if (CheckCollisionPointRec(mouse, {dialog.x + 30, dialog.y + 402, 220, 40})) {
				return submitIngredientDialog(currentUser);
			}
			return false;
		}

		if (isHoursDialogOpen) {
			Rectangle dialog = {380, 155, 520, 420};
			if (!CheckCollisionPointRec(mouse, dialog)) {
				isHoursDialogOpen = false;
				return false;
			}

			if (currentUser.canManageAllBranches() && !branches.empty()) {
				const int visBr = 3;
				int maxScroll = maxVal(0, branches.size() - visBr);
				hoursBranchScroll = clampVal(hoursBranchScroll, 0, maxScroll);
				float bx = dialog.x + 30.0f;
				if (branches.size() > visBr) {
					if (CheckCollisionPointRec(mouse, {bx, dialog.y + 102, 26, 32})) {
						hoursBranchScroll = maxVal(0, hoursBranchScroll - 1);
						return false;
					}
					bx += 32.0f;
				}
				int shown = minVal(branches.size() - hoursBranchScroll, visBr);
				float pillW = branches.size() > visBr ? 126.0f : 148.0f;
				for (int i = 0; i < shown; ++i) {
					int idx = hoursBranchScroll + i;
					if (CheckCollisionPointRec(mouse, {bx + i * (pillW + 8.0f), dialog.y + 102, pillW, 32})) {
						hoursDialogBranchIdx = idx;
						openTimeInput = branches[idx].getOpeningHours().getOpenTime();
						closeTimeInput = branches[idx].getOpeningHours().getCloseTime();
						return false;
					}
				}
				if (branches.size() > visBr &&
					CheckCollisionPointRec(mouse, {bx + shown * (pillW + 8.0f), dialog.y + 102, 26, 32})) {
					hoursBranchScroll = minVal(maxScroll, hoursBranchScroll + 1);
					return false;
				}
			}

			if (CheckCollisionPointRec(mouse, {dialog.x + 30, dialog.y + 176, 220, 38})) hoursDialogField = 0;
			if (CheckCollisionPointRec(mouse, {dialog.x + 270, dialog.y + 176, 220, 38})) hoursDialogField = 1;

			const char* presetOpen[] = {"06:30", "07:00", "08:00"};
			const char* presetClose[] = {"22:00", "22:30", "23:00"};
			for (int p = 0; p < 3; ++p) {
				if (CheckCollisionPointRec(mouse, {dialog.x + 30 + p * 156.0f, dialog.y + 252, 148, 32})) {
					openTimeInput = presetOpen[p];
					closeTimeInput = presetClose[p];
				}
			}

			if (CheckCollisionPointRec(mouse, {dialog.x + 270, dialog.y + 350, 220, 42})) {
				isHoursDialogOpen = false;
				return false;
			}
			if (CheckCollisionPointRec(mouse, {dialog.x + 30, dialog.y + 350, 220, 42})) {
				return submitOpeningHoursDialog(currentUser);
			}
			return false;
		}

		if (CheckCollisionPointRec(mouse, {245, 154, 210, 34})) {
			managementSubTab = 0;
			isIngSearchFocused = false;
			return false;
		}
		if (CheckCollisionPointRec(mouse, {465, 154, 220, 34})) {
			managementSubTab = 1;
			isMenuSearchFocused = false;
			return false;
		}

		if (managementSubTab == 0) {
			bool canEditMenu = currentUser.canManageAllBranches();
			Rectangle searchBox = {698, 154, canEditMenu ? 326.0f : 547.0f, 34};
			if (HandleSearchBoxClick(searchBox, menuSearch, isMenuSearchFocused, mouse)) {
				menuScrollOffset = 0;
				return false;
			}

			Vector<int> filteredIndices = buildFilteredMenuIndices();
			const int visibleRows = 8;
			int total = filteredIndices.size();
			int maxScroll = maxVal(0, total - visibleRows);

			if (total > visibleRows) {
				if (CheckCollisionPointRec(mouse, {1160, 194, 34, 28})) {
					menuScrollOffset = maxVal(0, menuScrollOffset - 1);
					return false;
				}
				if (CheckCollisionPointRec(mouse, {1200, 194, 34, 28})) {
					menuScrollOffset = minVal(maxScroll, menuScrollOffset + 1);
					return false;
				}
			}

			if (canEditMenu && CheckCollisionPointRec(mouse, {1035, 154, 210, 34})) {
				isMenuDialogOpen = true;
				menuDialogMode = 0;
				editingProductIndex = -1;
				int maxCodeNum = 100;
				for (int i = 0; i < products.size(); ++i) {
					if (products[i].code.startsWith("M") && products[i].code.size() > 1) {
						maxCodeNum = maxVal(maxCodeNum, products[i].code.substr(1).toInt(100));
					}
				}
				menuCodeInput = String("M") + toString(maxCodeNum + 1);
				menuNameInput = "";
				menuCategoryInput = "Món chính";
				menuPriceInput = "";
				menuDialogField = 1;
				return false;
			}

			if (canEditMenu) {
				int rowY = 270;
				for (int r = 0; r < visibleRows; ++r) {
					int fPos = menuScrollOffset + r;
					if (fPos >= total) break;
					int i = filteredIndices[fPos];
					if (CheckCollisionPointRec(mouse, {1025, static_cast<float>(rowY + 8), 86, 30})) {
						isMenuDialogOpen = true;
						menuDialogMode = 1;
						editingProductIndex = i;
						menuCodeInput = products[i].code;
						menuNameInput = products[i].name;
						menuCategoryInput = products[i].category;
						menuPriceInput = toString(products[i].price);
						menuDialogField = 1;
						return false;
					}
					if (CheckCollisionPointRec(mouse, {1121, static_cast<float>(rowY + 8), 86, 30})) {
						String deletedName = products[i].name;
						String deletedCode = products[i].code;
						products.eraseAt(i);
						menuLookup.removeItem(deletedCode);
						menuScrollOffset = clampVal(menuScrollOffset, 0, maxVal(0, buildFilteredMenuIndices().size() - visibleRows));
						message = String("Đã xoá món ăn: ") + deletedName;
						return true;
					}
					rowY += 48;
				}
			}
			return false;
		}

		// Sub-tab 1: Kho nguyên liệu & Giờ mở cửa
		bool isChainMgr = currentUser.canManageAllBranches();
		bool canAdjustStock = currentUser.canManageBranches();

		Rectangle ingSearchBox = {698, 154, isChainMgr ? 306.0f : 547.0f, 34};
		if (HandleSearchBoxClick(ingSearchBox, ingredientSearch, isIngSearchFocused, mouse)) {
			ingredientScrollOffset = 0;
			return false;
		}

		if (isChainMgr && CheckCollisionPointRec(mouse, {1015, 154, 230, 34})) {
			isIngredientDialogOpen = true;
			ingIdInput = "";
			ingNameInput = "";
			ingUnitInput = "kg";
			ingInitialStockInput = "50";
			ingDialogField = 0;
			return false;
		}

		if (!isChainMgr) {
			for (int i = 0; i < branches.size(); ++i) {
				if (branches[i].getId() == currentUser.getBranchId()) {
					selectedInventoryBranch = i;
					break;
				}
			}
		}

		int branchCardY = 198;
		if (isChainMgr && !branches.empty()) {
			const int maxVisBranches = 4;
			int totalBr = branches.size();
			float startX = 325.0f;
			if (totalBr > maxVisBranches) {
				if (CheckCollisionPointRec(mouse, {325, 198, 28, 28})) {
					invBranchScrollOffset = maxVal(0, invBranchScrollOffset - 1);
					return false;
				}
				startX = 360.0f;
			}
			int shown = minVal(totalBr - invBranchScrollOffset, maxVisBranches);
			for (int b = 0; b < shown; ++b) {
				int bIdx = invBranchScrollOffset + b;
				Rectangle bPill = {startX + b * 204.0f, 198.0f, 196.0f, 28.0f};
				if (CheckCollisionPointRec(mouse, bPill)) {
					selectedInventoryBranch = bIdx;
					return false;
				}
			}
			if (totalBr > maxVisBranches && CheckCollisionPointRec(mouse, {startX + shown * 204.0f, 198, 28, 28})) {
				invBranchScrollOffset = minVal(totalBr - maxVisBranches, invBranchScrollOffset + 1);
				return false;
			}
			branchCardY = 234;
		}

		if (branches.empty()) return false;
		selectedInventoryBranch = clampVal(selectedInventoryBranch, 0, branches.size() - 1);
		Branch& activeBranch = branches[selectedInventoryBranch];

		bool canEditBranchHours = isChainMgr ||
			(currentUser.canManageBranches() && activeBranch.getId() == currentUser.getBranchId());
		if (canEditBranchHours && CheckCollisionPointRec(mouse, {1035, static_cast<float>(branchCardY + 10), 194, 32})) {
			isHoursDialogOpen = true;
			hoursDialogBranchIdx = selectedInventoryBranch;
			hoursBranchScroll = clampVal(selectedInventoryBranch - 1, 0, maxVal(0, branches.size() - 3));
			openTimeInput = activeBranch.getOpeningHours().getOpenTime();
			closeTimeInput = activeBranch.getOpeningHours().getCloseTime();
			hoursDialogField = 0;
			return false;
		}

		Vector<int> filteredIngIndices = buildFilteredIngredientIndices();
		int tableHeaderY = branchCardY + 62;
		int visibleIngRows = isChainMgr ? 6 : 7;
		int totalIng = filteredIngIndices.size();
		int rowY = tableHeaderY + 38;

		for (int r = 0; r < visibleIngRows; ++r) {
			int fPos = ingredientScrollOffset + r;
			if (fPos >= totalIng) break;
			int idx = filteredIngIndices[fPos];
			const IngredientType& ing = ingredientTypes[idx];

			if (canAdjustStock && CheckCollisionPointRec(mouse, {915, static_cast<float>(rowY + 8), 90, 30})) {
				activeBranch.addStock(ing.id, 10);
				message = String("Đã nhập +10 ") + ing.unit + " " + ing.name + " vào " + activeBranch.getName();
				return true;
			}
			if (canAdjustStock && activeBranch.getStock(ing.id) >= 5 &&
				CheckCollisionPointRec(mouse, {1015, static_cast<float>(rowY + 8), 90, 30})) {
				activeBranch.removeStock(ing.id, 5);
				message = String("Đã xuất -5 ") + ing.unit + " " + ing.name + " khỏi " + activeBranch.getName();
				return true;
			}
			if (isChainMgr && ingredientTypes.size() > 1 &&
				CheckCollisionPointRec(mouse, {1125, static_cast<float>(rowY + 8), 88, 30})) {
				String removedName = ing.name;
				ingredientTypes.eraseAt(idx);
				ingredientScrollOffset = clampVal(ingredientScrollOffset, 0, maxVal(0, buildFilteredIngredientIndices().size() - visibleIngRows));
				message = String("Đã xoá loại nguyên liệu: ") + removedName;
				return true;
			}
			rowY += 48;
		}
		return false;
	}

	if (activeTab == 4) {
		bool isChainMgr = currentUser.canManageAllBranches();
		bool canManage = currentUser.canManageBranches();

		if (canManage) {
			if (CheckCollisionPointRec(mouse, {371, 160, 142, 36})) { focusedField = 0; return false; }
			if (CheckCollisionPointRec(mouse, {521, 160, 108, 36})) { focusedField = 1; return false; }
			if (CheckCollisionPointRec(mouse, {637, 160, 108, 36})) { focusedField = 2; return false; }
			focusedField = -1;

			if (CheckCollisionPointRec(mouse, {753, 160, 26, 36}) && requiredStaffInput > 1) {
				requiredStaffInput--;
				return false;
			}
			if (CheckCollisionPointRec(mouse, {835, 160, 26, 36}) && requiredStaffInput < 10) {
				requiredStaffInput++;
				return false;
			}

			if (isChainMgr && !branches.empty() && CheckCollisionPointRec(mouse, {869, 160, 102, 36})) {
				scheduleBranchIndex = (scheduleBranchIndex + 1) % branches.size();
				return false;
			}

			if (CheckCollisionPointRec(mouse, {245, 160, 118, 36})) {
				if (!validDate(dateInput) || !validTime(startInput) || !validTime(endInput) || startInput >= endInput) {
					message = "Ngày hoặc giờ không hợp lệ! Định dạng chuẩn: YYYY-MM-DD và HH:MM (giờ vào < giờ ra).";
					return true;
				}
				String targetBranchId = currentUser.getBranchId();
				if (isChainMgr && !branches.empty()) {
					targetBranchId = branches[scheduleBranchIndex].getId();
				}
				String newId = scheduleService.generateNextShiftId();
				scheduleService.openOpenShift(newId, dateInput, startInput, endInput, 30, targetBranchId, requiredStaffInput);
				scheduleService.notifyShiftManager(isChainMgr ? "ALL" : currentUser.getBranchId());
				message = String("Đã tạo ca ") + newId + " (" + toString(requiredStaffInput) + " NV) cho " + targetBranchId + "!";
				return true;
			}

			Rectangle checkBtn = isChainMgr ? Rectangle{979, 160, 266, 36} : Rectangle{869, 160, 260, 36};
			if (CheckCollisionPointRec(mouse, checkBtn)) {
				if (isChainMgr) {
					scheduleService.notifyShiftManager("ALL");
					message = "Đã kiểm tra độ phủ ca cho TOÀN BỘ các chi nhánh!";
				} else {
					scheduleService.notifyShiftManager(currentUser.getBranchId());
					message = String("Đã kiểm tra độ phủ ca cho chi nhánh ") + currentUser.getBranchId() + "!";
				}
				return true;
			}
		}

		if (isChainMgr && !branches.empty()) {
			if (CheckCollisionPointRec(mouse, {300, 205, 92, 28})) {
				scheduleFilterBranch = -1;
				scheduleScrollOffset = 0;
				return false;
			}
			const int maxVisBr = 4;
			int maxScroll = maxVal(0, branches.size() - maxVisBr);
			float startX = 400.0f;
			if (branches.size() > maxVisBr) {
				if (CheckCollisionPointRec(mouse, {400, 205, 26, 28})) {
					scheduleFilterScroll = maxVal(0, scheduleFilterScroll - 1);
					return false;
				}
				startX = 432.0f;
			}
			int shown = minVal(branches.size() - scheduleFilterScroll, maxVisBr);
			for (int b = 0; b < shown; ++b) {
				int bIdx = scheduleFilterScroll + b;
				if (CheckCollisionPointRec(mouse, {startX + b * 96.0f, 205, 88, 28})) {
					scheduleFilterBranch = bIdx;
					scheduleScrollOffset = 0;
					return false;
				}
			}
			if (branches.size() > maxVisBr && CheckCollisionPointRec(mouse, {startX + shown * 96.0f, 205, 26, 28})) {
				scheduleFilterScroll = minVal(maxScroll, scheduleFilterScroll + 1);
				return false;
			}
		}

		Vector<Schedule*> visibleSchedules = buildVisibleSchedules(currentUser);
		const int maxVisibleShifts = 5;
		int totalShifts = visibleSchedules.size();
		String scheduleToDelete;

		for (int r = 0; r < maxVisibleShifts; ++r) {
			int idx = scheduleScrollOffset + r;
			if (idx >= totalShifts) break;
			Schedule* schedule = visibleSchedules[idx];
			int cardY = 244 + r * 86;
			bool alreadyJoined = schedule->hasEmployee(currentUser.getId());
			bool canDeleteShift = isChainMgr || (canManage && schedule->getBranchId() == currentUser.getBranchId());

			if (!isChainMgr && CheckCollisionPointRec(mouse, {655, static_cast<float>(cardY + 23), 96, 32})) {
				if (alreadyJoined) {
					const Timekeeping* tk = findTimekeeping(currentUser.getId());
					if (tk && tk->hasRecordForShift(schedule->getId())) {
						message = String("Không thể huỷ đăng ký ca ") + schedule->getId() + " vì đã phát sinh dữ liệu chấm công!";
						return true;
					}
					if (scheduleService.unregisterFromShift(currentUser, schedule->getId())) {
						scheduleService.notifyShiftManager(currentUser.getBranchId());
						message = String("Đã huỷ đăng ký ca ") + schedule->getId() + ".";
					} else {
						message = "Không thể huỷ đăng ký ca này!";
					}
					return true;
				} else if (schedule->isOpenShift() && !schedule->hasCoverage()) {
					if (currentUser.registerForEmptyShift(scheduleService, schedule->getId())) {
						scheduleService.notifyShiftManager(currentUser.getBranchId());
						message = String("Đăng ký ca ") + schedule->getId() + " thành công!";
					} else {
						message = "Không thể đăng ký ca này (khác chi nhánh hoặc ca đã đầy)!";
					}
					return true;
				}
			}
			if (canDeleteShift && CheckCollisionPointRec(mouse, {761, static_cast<float>(cardY + 23), 96, 32})) {
				scheduleToDelete = schedule->getId();
				break;
			}
		}
		if (!scheduleToDelete.empty()) {
			if (scheduleService.deleteSchedule(scheduleToDelete)) {
				scheduleService.notifyShiftManager(isChainMgr ? "ALL" : currentUser.getBranchId());
				message = String("Đã xoá ca làm việc: ") + scheduleToDelete;
			} else {
				message = "Không thể xoá ca làm việc!";
			}
			return true;
		}
		return false;
	}

	if (activeTab == 5) {
		bool isChainMgr = currentUser.canManageAllBranches();
		bool canManage = currentUser.canManageBranches();

		if (canManage && !isChainMgr) {
			if (CheckCollisionPointRec(mouse, {245, 154, 215, 32})) {
				attendanceSubTab = 0;
				return false;
			}
			if (CheckCollisionPointRec(mouse, {470, 154, 275, 32})) {
				attendanceSubTab = 1;
				return false;
			}
		}

		int effectiveSubTab = isChainMgr ? 1 : (canManage ? attendanceSubTab : 0);
		if (effectiveSubTab == 1) {
			if (isChainMgr && !branches.empty()) {
				if (CheckCollisionPointRec(mouse, {350, 156, 100, 28})) {
					attendanceBranchFilter = -1;
					staffAttendanceScroll = 0;
					return false;
				}
				const int maxVisBr = 4;
				int maxScroll = maxVal(0, branches.size() - maxVisBr);
				float startX = 460.0f;
				if (branches.size() > maxVisBr) {
					if (CheckCollisionPointRec(mouse, {460, 156, 26, 28})) {
						attendanceBranchScroll = maxVal(0, attendanceBranchScroll - 1);
						return false;
					}
					startX = 492.0f;
				}
				int shown = minVal(branches.size() - attendanceBranchScroll, maxVisBr);
				for (int b = 0; b < shown; ++b) {
					int bIdx = attendanceBranchScroll + b;
					if (CheckCollisionPointRec(mouse, {startX + b * 175.0f, 156, 167, 28})) {
						attendanceBranchFilter = bIdx;
						staffAttendanceScroll = 0;
						return false;
					}
				}
				if (branches.size() > maxVisBr && CheckCollisionPointRec(mouse, {startX + shown * 175.0f, 156, 26, 28})) {
					attendanceBranchScroll = minVal(maxScroll, attendanceBranchScroll + 1);
					return false;
				}
			}
			return false;
		}

		int baseY = canManage ? 196 : 158;
		Timekeeping* records = getOrCreateTimekeeping(currentUser.getId());
		String activeShiftId = records ? records->getActiveShiftId() : String();
		Vector<Schedule*> myShifts = buildUserAssignedSchedules(currentUser);

		if (activeShiftId.empty() && !myShifts.empty()) {
			const int maxPills = 3;
			int maxScroll = maxVal(0, myShifts.size() - maxPills);
			float px = 395.0f;
			if (myShifts.size() > maxPills) {
				if (CheckCollisionPointRec(mouse, {px, static_cast<float>(baseY), 28, 32})) {
					myShiftPillScroll = maxVal(0, myShiftPillScroll - 1);
					return false;
				}
				px += 34.0f;
			}
			int shown = minVal(myShifts.size() - myShiftPillScroll, maxPills);
			for (int i = 0; i < shown; ++i) {
				int sIdx = myShiftPillScroll + i;
				if (CheckCollisionPointRec(mouse, {px + i * 256.0f, static_cast<float>(baseY), 248, 32})) {
					selectedCheckInShiftIdx = sIdx;
					return false;
				}
			}
			if (myShifts.size() > maxPills && CheckCollisionPointRec(mouse, {px + shown * 256.0f, static_cast<float>(baseY), 28, 32})) {
				myShiftPillScroll = minVal(maxScroll, myShiftPillScroll + 1);
				return false;
			}
		}

		int btnY = baseY + 42;
		if (CheckCollisionPointRec(mouse, {245, static_cast<float>(btnY), 195, 38})) {
			if (!activeShiftId.empty()) {
				message = String("Bạn đang trong ca ") + activeShiftId + "! Vui lòng Check-out trước khi vào ca mới.";
				return true;
			}
			if (myShifts.empty()) {
				message = "Bạn chưa đăng ký ca trực nào! Hãy đăng ký ca bên tab 'Lịch làm & Phân ca'.";
				return true;
			}
			selectedCheckInShiftIdx = clampVal(selectedCheckInShiftIdx, 0, myShifts.size() - 1);
			String shiftId = myShifts[selectedCheckInShiftIdx]->getId();
			String nowTs = DataManager::currentTimestamp();
			if (records && records->checkIn(shiftId, nowTs)) {
				message = String("Điểm danh vào ca (Check-in) #") + shiftId + " thành công lúc " + nowTs + "!";
			} else {
				message = String("Bạn đã hoàn tất chấm công cho ca #") + shiftId + " trong ngày hôm nay!";
			}
			return true;
		}
		if (CheckCollisionPointRec(mouse, {452, static_cast<float>(btnY), 195, 38})) {
			if (activeShiftId.empty()) {
				message = "Không có ca nào đang mở để Check-out! Hãy nhấn 'VÀO CA' trước.";
				return true;
			}
			String nowTs = DataManager::currentTimestamp();
			if (records && records->checkOut(activeShiftId, nowTs)) {
				message = String("Điểm danh ra ca (Check-out) #") + activeShiftId + " thành công lúc " + nowTs + "!";
			} else {
				message = "Không tìm thấy lượt vào ca hợp lệ!";
			}
			return true;
		}
	}
	return false;
}

void ManagementUI::draw(Vector2 uiMouse, Vector2 rawMouse, int activeTab, Employee& currentUser) {
	bool dialogOpen = isDialogOpen();
	if (dialogOpen && !wasDialogOpen) dialogOpenTime = GetTime();
	wasDialogOpen = dialogOpen;
	if (managementSubTab != lastSubTab) {
		subTabChangeTime = GetTime();
		lastSubTab = managementSubTab;
	}

	Vector2 bgMouse = dialogOpen ? Vector2{-10000.0f, -10000.0f} : uiMouse;

	if (activeTab == 3) {
		drawInventoryTab(bgMouse, dialogOpen ? bgMouse : rawMouse, currentUser);
		float t = static_cast<float>((GetTime() - subTabChangeTime) / 0.25);
		if (t < 1.0f) {
			float a = 1.0f - Anim::EaseOutCubic(t);
			DrawRectangle(221, 194, 1059, 528, Color{245, 241, 232, static_cast<unsigned char>(255.0f * a)});
		}
		drawMenuDialog(rawMouse);
		drawIngredientDialog(rawMouse);
		drawOpeningHoursDialog(rawMouse, currentUser);
	} else if (activeTab == 4) {
		drawScheduleTab(uiMouse, currentUser);
	} else if (activeTab == 5) {
		drawAttendanceTab(uiMouse, currentUser);
	}
}

const String& ManagementUI::getMessage() const {
	return message;
}

void ManagementUI::setMessage(const String& msg) {
	message = msg;
}
