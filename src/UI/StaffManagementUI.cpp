#include "StaffManagementUI.h"
#include "UIFont.h"
#include "UIAnim.h"
#include "../services/DataManager.h"
#include "../services/SearchUtils.h"

#include <cctype>
#include <cmath>
#include <cstdio>

namespace {
static String generateUniqueAccountId(const Vector<AccountRecord>& accounts,
	const String& role, const String& branchId) {
	if (role == "Manager") {
		int maxNum = 0;
		for (int i = 0; i < accounts.size(); ++i) {
			if (accounts[i].id.startsWith("MGR") && accounts[i].id.size() > 3) {
				maxNum = maxVal(maxNum, accounts[i].id.substr(3).toInt(0));
			}
		}
		char buf[16];
		std::snprintf(buf, sizeof(buf), "MGR%03d", maxNum + 1);
		return String(buf);
	}

	int brNum = 1;
	if (branchId.size() >= 3) {
		brNum = maxVal(1, branchId.substr(2).toInt(1));
	}
	char prefix[16];
	std::snprintf(prefix, sizeof(prefix), "EMP%02d", brNum);
	String pfx(prefix);

	int maxSeq = 0;
	for (int i = 0; i < accounts.size(); ++i) {
		if (accounts[i].id.startsWith(pfx.c_str()) && accounts[i].id.size() > pfx.size()) {
			maxSeq = maxVal(maxSeq, accounts[i].id.substr(pfx.size()).toInt(0));
		}
	}
	char fullBuf[24];
	std::snprintf(fullBuf, sizeof(fullBuf), "%s%02d", prefix, maxSeq + 1);
	return String(fullBuf);
}

static bool isValidAccountToken(const String& s) {
	if (s.empty()) return false;
	for (std::size_t i = 0; i < s.size(); ++i) {
		unsigned char c = static_cast<unsigned char>(s[i]);
		if (c <= 32 || c > 126 || c == '|') return false;
	}
	return true;
}
} // namespace

StaffManagementUI::StaffManagementUI() {}

void StaffManagementUI::resetState() {
	selectedBranchFilter = -1;
	branchFilterScroll = 0;
	tableScrollOffset = 0;
	staffSearch.clear();
	isSearchFocused = false;
	isStaffModalOpen = false;
	isChangePassModalOpen = false;
	inputStaffPassword.clear();
	inputOldPassword.clear();
	inputNewPassword.clear();
	inputConfirmPassword.clear();
}

Vector<int> StaffManagementUI::buildVisibleAccountIndices(const Vector<AccountRecord>& accounts,
	const Vector<Branch>& branches, const Employee& currentUser) const {
	Vector<int> visibleIdx;
	if (!currentUser.canManageBranches()) return visibleIdx;

	bool isChainMgr = currentUser.canManageAllBranches();
	for (int i = 0; i < accounts.size(); ++i) {
		const AccountRecord& a = accounts[i];
		if (!isChainMgr) {
			if (a.branchId != currentUser.getBranchId() || a.role != "Employee") continue;
		} else {
			if (selectedBranchFilter >= 0 && selectedBranchFilter < branches.size()) {
				if (a.branchId != branches[selectedBranchFilter].getId()) continue;
			}
		}

		const char* roleVi = (a.role == "ChainManager") ? "Giám đốc chuỗi"
			: ((a.role == "Manager") ? "Quản lý chi nhánh" : "Nhân viên");
		String searchable = a.id + " " + a.name + " " + a.username + " " + a.role + " " + roleVi + " " + a.branchId;
		if (!SearchUtils::matchesQuery(searchable, staffSearch)) continue;

		visibleIdx.push_back(i);
	}
	return visibleIdx;
}

void StaffManagementUI::openAddStaffModal(const Employee& currentUser,
	const Vector<Branch>& branches, const Vector<AccountRecord>& accounts) {
	if (!currentUser.canManageBranches()) return;

	isStaffModalOpen = true;
	staffModalMode = 0;
	editingAccountIdx = -1;
	modalBranchScroll = 0;

	bool isChainMgr = currentUser.canManageAllBranches();
	inputStaffRole = "Employee";
	if (isChainMgr) {
		if (selectedBranchFilter >= 0 && selectedBranchFilter < branches.size()) {
			inputStaffBranchId = branches[selectedBranchFilter].getId();
		} else {
			inputStaffBranchId = branches.empty() ? String("BR001") : branches.front().getId();
		}
	} else {
		inputStaffBranchId = currentUser.getBranchId();
	}

	inputStaffId = generateUniqueAccountId(accounts, inputStaffRole, inputStaffBranchId);
	String suffix = inputStaffId.size() > 3 ? inputStaffId.substr(3) : String("0101");
	inputStaffUsername = String("employee") + suffix;
	inputStaffPassword = String("emp") + suffix + "pass";
	inputStaffName = String("Nhân viên mới ") + suffix;
	staffModalField = 0;
}

void StaffManagementUI::openEditStaffModal(int accountIdx, const Employee& currentUser,
	const Vector<AccountRecord>& accounts) {
	if (!currentUser.canManageBranches()) return;
	if (accountIdx < 0 || accountIdx >= accounts.size()) return;

	const AccountRecord& acc = accounts[accountIdx];
	if (!currentUser.canManageAllBranches()) {
		if (acc.branchId != currentUser.getBranchId() || acc.role != "Employee") return;
	}

	isStaffModalOpen = true;
	staffModalMode = 1;
	editingAccountIdx = accountIdx;
	modalBranchScroll = 0;

	inputStaffId = acc.id;
	inputStaffName = acc.name;
	inputStaffUsername = acc.username;
	inputStaffPassword = "";
	inputStaffBranchId = acc.branchId;
	inputStaffRole = acc.role;
	staffModalField = 0;
}

void StaffManagementUI::openChangePassModal() {
	isChangePassModalOpen = true;
	inputOldPassword = "";
	inputNewPassword = "";
	inputConfirmPassword = "";
	changePassField = 0;
}

bool StaffManagementUI::submitStaffModal(Vector<AccountRecord>& accounts,
	const Employee& currentUser, String& statusMessage, int& statusVersion) {
	if (!currentUser.canManageBranches()) {
		isStaffModalOpen = false;
		statusVersion++;
		statusMessage = "Bạn không có quyền quản lý tài khoản nhân sự!";
		return false;
	}

	bool isChainMgr = currentUser.canManageAllBranches();
	String trimmedName = SearchUtils::trimWhitespace(inputStaffName);
	String trimmedUser = SearchUtils::trimWhitespace(inputStaffUsername);

	if (trimmedName.empty() || trimmedUser.empty()) {
		Anim::Deny({410, 545, 220, 42});
		statusVersion++;
		statusMessage = "Vui lòng nhập đầy đủ Họ tên và Tên tài khoản!";
		return false;
	}
	if (!isValidAccountToken(trimmedUser)) {
		Anim::Deny({410, 545, 220, 42});
		statusVersion++;
		statusMessage = "Tên tài khoản không được chứa khoảng trắng hoặc ký tự có dấu!";
		return false;
	}

	for (int i = 0; i < accounts.size(); ++i) {
		if (staffModalMode == 1 && i == editingAccountIdx) continue;
		if (accounts[i].username == trimmedUser) {
			Anim::Deny({410, 545, 220, 42});
			statusVersion++;
			statusMessage = String("Tên tài khoản '") + trimmedUser + "' đã tồn tại! Vui lòng chọn tên khác.";
			return false;
		}
	}

	// Quản lý chi nhánh luôn bị khoá cứng ở vai trò Employee thuộc đúng chi nhánh của mình
	if (!isChainMgr) {
		inputStaffRole = "Employee";
		inputStaffBranchId = currentUser.getBranchId();
	}

	if (staffModalMode == 0) {
		if (inputStaffPassword.size() < 4 || !isValidAccountToken(inputStaffPassword)) {
			Anim::Deny({410, 545, 220, 42});
			statusVersion++;
			statusMessage = "Mật khẩu khởi tạo phải từ 4 ký tự trở lên và không chứa dấu cách!";
			return false;
		}
		if (inputStaffRole != "Manager") {
			inputStaffRole = "Employee";
		}

		String newId = generateUniqueAccountId(accounts, inputStaffRole, inputStaffBranchId);
		AccountRecord acc(newId, trimmedUser, trimmedName, inputStaffRole, inputStaffBranchId, inputStaffPassword, nullptr);
		accounts.push_back(acc);

		SaveAccountsToFile(accounts);
		statusVersion++;
		statusMessage = String("Đã thêm tài khoản ") + trimmedUser + " (" + trimmedName + ") thành công!";
	} else if (staffModalMode == 1 && editingAccountIdx >= 0 && editingAccountIdx < accounts.size()) {
		AccountRecord& acc = accounts[editingAccountIdx];

		if (!isChainMgr && (acc.branchId != currentUser.getBranchId() || acc.role != "Employee")) {
			isStaffModalOpen = false;
			statusVersion++;
			statusMessage = "Không đủ quyền chỉnh sửa tài khoản này!";
			return false;
		}

		if (!inputStaffPassword.empty()) {
			if (inputStaffPassword.size() < 4 || !isValidAccountToken(inputStaffPassword)) {
				Anim::Deny({410, 545, 220, 42});
				statusVersion++;
				statusMessage = "Mật khẩu mới phải từ 4 ký tự trở lên và không chứa dấu cách!";
				return false;
			}
			acc.password = inputStaffPassword;
		}

		acc.name = trimmedName;
		acc.username = trimmedUser;

		// Bảo vệ tài khoản Giám đốc chuỗi không bị hạ quyền hoặc đổi chi nhánh khỏi ALL
		if (acc.role == "ChainManager") {
			acc.branchId = "ALL";
		} else if (isChainMgr) {
			acc.role = (inputStaffRole == "Manager") ? "Manager" : "Employee";
			acc.branchId = inputStaffBranchId;
		}

		SaveAccountsToFile(accounts);
		statusVersion++;
		statusMessage = String("Đã cập nhật tài khoản: ") + trimmedUser + " (" + trimmedName + ")!";
	}

	isStaffModalOpen = false;
	return true;
}

bool StaffManagementUI::submitChangePassModal(Vector<AccountRecord>& accounts,
	Employee& currentUser, String& statusMessage, int& statusVersion) {
	if (inputOldPassword.empty() || inputNewPassword.empty()) {
		Anim::Deny({430, 475, 200, 42});
		statusVersion++;
		statusMessage = "Vui lòng nhập đầy đủ mật khẩu hiện tại và mật khẩu mới!";
		return false;
	}

	AccountRecord* targetAcc = nullptr;
	for (int i = 0; i < accounts.size(); ++i) {
		if (accounts[i].username == currentUser.getUsername()) {
			targetAcc = &accounts[i];
			break;
		}
	}

	if (!targetAcc) {
		Anim::Deny({430, 475, 200, 42});
		statusVersion++;
		statusMessage = "Không tìm thấy thông tin tài khoản hiện tại!";
		return false;
	}

	if (inputOldPassword != targetAcc->password) {
		Anim::Deny({430, 475, 200, 42});
		statusVersion++;
		statusMessage = "Mật khẩu hiện tại không chính xác!";
		return false;
	}

	if (inputNewPassword.size() < 4 || !isValidAccountToken(inputNewPassword)) {
		Anim::Deny({430, 475, 200, 42});
		statusVersion++;
		statusMessage = "Mật khẩu mới phải từ 4 ký tự trở lên và không chứa khoảng trắng!";
		return false;
	}

	if (inputNewPassword != inputConfirmPassword) {
		Anim::Deny({430, 475, 200, 42});
		statusVersion++;
		statusMessage = "Xác nhận mật khẩu mới không khớp!";
		return false;
	}

	targetAcc->password = inputNewPassword;
	SaveAccountsToFile(accounts);

	isChangePassModalOpen = false;
	statusVersion++;
	statusMessage = "Đổi mật khẩu thành công! Mật khẩu mới đã được cập nhật.";
	return true;
}

void StaffManagementUI::deleteStaff(int accountIdx, Vector<AccountRecord>& accounts,
	const Employee& currentUser, String& statusMessage, int& statusVersion) {
	if (!currentUser.canManageBranches()) return;
	if (accountIdx < 0 || accountIdx >= accounts.size()) return;

	const AccountRecord& target = accounts[accountIdx];
	if (target.username == currentUser.getUsername()) {
		statusVersion++;
		statusMessage = "Bạn không thể tự xoá tài khoản đang đăng nhập!";
		return;
	}
	if (target.role == "ChainManager") {
		statusVersion++;
		statusMessage = "Không thể xoá tài khoản Giám đốc chuỗi của hệ thống!";
		return;
	}
	if (!currentUser.canManageAllBranches() &&
		(target.branchId != currentUser.getBranchId() || target.role != "Employee")) {
		statusVersion++;
		statusMessage = "Không đủ quyền: Quản lý chi nhánh chỉ được xoá nhân viên thuộc chi nhánh mình!";
		return;
	}

	String deletedUser = target.username;
	String deletedName = target.name;
	accounts.eraseAt(accountIdx);
	SaveAccountsToFile(accounts);

	statusVersion++;
	statusMessage = String("Đã xoá tài khoản: ") + deletedUser + " (" + deletedName + ")!";
}

void StaffManagementUI::handleScroll(Vector2 /*mouse*/, float wheelMove) {
	if (std::fabs(wheelMove) < 0.01f || isModalOpen()) return;
	int step = (wheelMove > 0) ? -1 : 1;
	tableScrollOffset = maxVal(0, tableScrollOffset + step);
}

bool StaffManagementUI::handleInput(int key, int charPressed, Vector<AccountRecord>& accounts,
	Employee& currentUser, String& statusMessage, int& statusVersion) {
	if (isChangePassModalOpen) {
		if (key == KEY_ESCAPE) { isChangePassModalOpen = false; return false; }
		if (key == KEY_ENTER) return submitChangePassModal(accounts, currentUser, statusMessage, statusVersion);
		if (key == KEY_TAB) { changePassField = (changePassField + 1) % 3; return false; }

		String* target = (changePassField == 0) ? &inputOldPassword
			: ((changePassField == 1) ? &inputNewPassword : &inputConfirmPassword);
		if (key == KEY_BACKSPACE && !target->empty()) {
			target->pop_back();
			return false;
		}
		if (charPressed > 32 && charPressed <= 126 && charPressed != '|' && target->size() < 24) {
			target->push_back(static_cast<char>(charPressed));
			return false;
		}
		return false;
	}

	if (isStaffModalOpen) {
		if (!currentUser.canManageBranches()) {
			isStaffModalOpen = false;
			return false;
		}
		if (key == KEY_ESCAPE) { isStaffModalOpen = false; return false; }
		if (key == KEY_ENTER) return submitStaffModal(accounts, currentUser, statusMessage, statusVersion);
		if (key == KEY_TAB) { staffModalField = (staffModalField + 1) % 3; return false; }

		String* target = nullptr;
		if (staffModalField == 0) target = &inputStaffName;
		else if (staffModalField == 1) target = &inputStaffUsername;
		else if (staffModalField == 2) target = &inputStaffPassword;

		if (target) {
			if (key == KEY_BACKSPACE && !target->empty()) {
				PopUtf8Char(*target);
				return false;
			}
			if (charPressed >= 32 && charPressed != '|') {
				if (staffModalField == 1 || staffModalField == 2) {
					if (charPressed > 32 && charPressed <= 126 && target->size() < 24) {
						target->push_back(static_cast<char>(charPressed));
					}
				} else {
					AppendUtf8Codepoint(*target, charPressed, 36);
				}
				return false;
			}
		}
		return false;
	}

	if (isSearchFocused && currentUser.canManageBranches()) {
		if (key == KEY_ESCAPE) {
			if (!staffSearch.empty()) { staffSearch.clear(); tableScrollOffset = 0; }
			else isSearchFocused = false;
			return false;
		}
		if (key == KEY_BACKSPACE && !staffSearch.empty()) {
			PopUtf8Char(staffSearch);
			tableScrollOffset = 0;
		}
		if (charPressed >= 32) {
			AppendUtf8Codepoint(staffSearch, charPressed, 36);
			tableScrollOffset = 0;
		}
	}
	return false;
}

bool StaffManagementUI::handleClick(Vector2 mouse, Vector<AccountRecord>& accounts,
	const Vector<Branch>& branches, Employee& currentUser,
	String& statusMessage, int& statusVersion) {
	if (isChangePassModalOpen) {
		Rectangle modal = {400, 180, 480, 370};
		if (!CheckCollisionPointRec(mouse, modal)) {
			isChangePassModalOpen = false;
			return false;
		}
		if (CheckCollisionPointRec(mouse, {modal.x + 30, modal.y + 94, 420, 36})) changePassField = 0;
		if (CheckCollisionPointRec(mouse, {modal.x + 30, modal.y + 162, 420, 36})) changePassField = 1;
		if (CheckCollisionPointRec(mouse, {modal.x + 30, modal.y + 230, 420, 36})) changePassField = 2;

		if (CheckCollisionPointRec(mouse, {modal.x + 30, modal.y + 295, 200, 42})) {
			return submitChangePassModal(accounts, currentUser, statusMessage, statusVersion);
		}
		if (CheckCollisionPointRec(mouse, {modal.x + 250, modal.y + 295, 200, 42})) {
			isChangePassModalOpen = false;
			return false;
		}
		return false;
	}

	if (!currentUser.canManageBranches()) return false;
	bool isChainMgr = currentUser.canManageAllBranches();

	if (isStaffModalOpen) {
		Rectangle modal = {380, 130, 520, 480};
		if (!CheckCollisionPointRec(mouse, modal)) {
			isStaffModalOpen = false;
			return false;
		}
		if (CheckCollisionPointRec(mouse, {modal.x + 30, modal.y + 88, 460, 36})) staffModalField = 0;
		if (CheckCollisionPointRec(mouse, {modal.x + 30, modal.y + 154, 460, 36})) staffModalField = 1;
		if (CheckCollisionPointRec(mouse, {modal.x + 30, modal.y + 220, 460, 36})) staffModalField = 2;

		bool editingChainMgr = (staffModalMode == 1 && editingAccountIdx >= 0 &&
			editingAccountIdx < accounts.size() && accounts[editingAccountIdx].role == "ChainManager");

		if (isChainMgr && !editingChainMgr) {
			if (CheckCollisionPointRec(mouse, {modal.x + 30, modal.y + 286, 150, 32})) inputStaffRole = "Employee";
			if (CheckCollisionPointRec(mouse, {modal.x + 190, modal.y + 286, 150, 32})) inputStaffRole = "Manager";

			const int maxVisBr = 4;
			int maxScroll = maxVal(0, branches.size() - maxVisBr);
			modalBranchScroll = clampVal(modalBranchScroll, 0, maxScroll);
			float bx = modal.x + 30.0f;
			if (branches.size() > maxVisBr) {
				if (CheckCollisionPointRec(mouse, {bx, modal.y + 348, 26, 30})) {
					modalBranchScroll = maxVal(0, modalBranchScroll - 1);
					return false;
				}
				bx += 32.0f;
			}
			int shown = minVal(branches.size() - modalBranchScroll, maxVisBr);
			float pillW = branches.size() > maxVisBr ? 92.0f : 108.0f;
			for (int b = 0; b < shown; ++b) {
				int bIdx = modalBranchScroll + b;
				Rectangle bp = {bx + b * (pillW + 8.0f), modal.y + 348, pillW, 30};
				if (CheckCollisionPointRec(mouse, bp)) {
					inputStaffBranchId = branches[bIdx].getId();
				}
			}
			if (branches.size() > maxVisBr &&
				CheckCollisionPointRec(mouse, {bx + shown * (pillW + 8.0f), modal.y + 348, 26, 30})) {
				modalBranchScroll = minVal(maxScroll, modalBranchScroll + 1);
				return false;
			}
		}

		if (CheckCollisionPointRec(mouse, {modal.x + 30, modal.y + 415, 220, 42})) {
			return submitStaffModal(accounts, currentUser, statusMessage, statusVersion);
		}
		if (CheckCollisionPointRec(mouse, {modal.x + 270, modal.y + 415, 220, 42})) {
			isStaffModalOpen = false;
			return false;
		}
		return false;
	}

	Rectangle searchBox = isChainMgr ? Rectangle{720, 154, 310, 34} : Rectangle{245, 154, 420, 34};
	if (HandleSearchBoxClick(searchBox, staffSearch, isSearchFocused, mouse)) {
		tableScrollOffset = 0;
		return false;
	}

	Rectangle addStaffBtn = {1040, 154, 205, 34};
	if (CheckCollisionPointRec(mouse, addStaffBtn)) {
		openAddStaffModal(currentUser, branches, accounts);
		return false;
	}

	if (isChainMgr) {
		if (CheckCollisionPointRec(mouse, {245, 154, 92, 34})) {
			selectedBranchFilter = -1;
			tableScrollOffset = 0;
			return false;
		}
		const int maxVisBr = 4;
		int maxScroll = maxVal(0, branches.size() - maxVisBr);
		branchFilterScroll = clampVal(branchFilterScroll, 0, maxScroll);
		float startX = 345.0f;
		if (branches.size() > maxVisBr) {
			if (CheckCollisionPointRec(mouse, {345, 154, 24, 34})) {
				branchFilterScroll = maxVal(0, branchFilterScroll - 1);
				return false;
			}
			startX = 374.0f;
		}
		int shown = minVal(branches.size() - branchFilterScroll, maxVisBr);
		float pillW = branches.size() > maxVisBr ? 72.0f : 86.0f;
		for (int b = 0; b < shown; ++b) {
			int bIdx = branchFilterScroll + b;
			Rectangle bp = {startX + b * (pillW + 6.0f), 154.0f, pillW, 34.0f};
			if (CheckCollisionPointRec(mouse, bp)) {
				selectedBranchFilter = bIdx;
				tableScrollOffset = 0;
				return false;
			}
		}
		if (branches.size() > maxVisBr &&
			CheckCollisionPointRec(mouse, {startX + shown * (pillW + 6.0f), 154, 24, 34})) {
			branchFilterScroll = minVal(maxScroll, branchFilterScroll + 1);
			return false;
		}
	}

	Vector<int> visibleIdx = buildVisibleAccountIndices(accounts, branches, currentUser);
	const int visRows = 8;
	int maxScroll = maxVal(0, visibleIdx.size() - visRows);
	tableScrollOffset = clampVal(tableScrollOffset, 0, maxScroll);

	int rowY = 236;
	for (int r = 0; r < visRows; ++r) {
		int pos = tableScrollOffset + r;
		if (pos >= visibleIdx.size()) break;
		int accIdx = visibleIdx[pos];

		Rectangle editBtn = {1050, static_cast<float>(rowY + 6), 84, 28};
		Rectangle delBtn = {1144, static_cast<float>(rowY + 6), 84, 28};

		if (CheckCollisionPointRec(mouse, editBtn)) {
			openEditStaffModal(accIdx, currentUser, accounts);
			return false;
		}
		bool canDelete = (accounts[accIdx].username != currentUser.getUsername() &&
			accounts[accIdx].role != "ChainManager");
		if (canDelete && CheckCollisionPointRec(mouse, delBtn)) {
			deleteStaff(accIdx, accounts, currentUser, statusMessage, statusVersion);
			return true;
		}
		rowY += 46;
	}

	return false;
}

void StaffManagementUI::draw(Vector2 uiMouse, Vector2 rawMouse, const Vector<AccountRecord>& accounts,
	const Vector<Branch>& branches, Employee& currentUser) {
	if (!currentUser.canManageBranches()) return;
	bool isChainMgr = currentUser.canManageAllBranches();

	DrawUiText("Quản lý Nhân Sự & Tài Khoản", 245, 104, 24, Color{35, 55, 53, 255});
	String subTitle = isChainMgr
		? String("Danh sách nhân sự toàn hệ thống")
		: (String("Nhân viên chi nhánh ") + currentUser.getBranchId());
	DrawUiTextFitted(subTitle.c_str(), 245, 134, 1000, 13, Color{104, 115, 108, 255});

	Rectangle searchBox = isChainMgr ? Rectangle{720, 154, 310, 34} : Rectangle{245, 154, 420, 34};
	DrawUiSearchBox(searchBox, staffSearch, "Tìm tên, mã NV, tài khoản...", !isModalOpen() && isSearchFocused, isModalOpen() ? uiMouse : rawMouse);

	Rectangle addStaffBtn = {1040, 154, 205, 34};
	Anim::Button(addStaffBtn, Color{35, 105, 78, 255}, uiMouse, true, 0.25f);
	DrawUiTextInRect(isChainMgr ? "+ THÊM NHÂN SỰ MỚI" : "+ THÊM NHÂN VIÊN", addStaffBtn, 12, RAYWHITE, 0, 6.0f);

	if (isChainMgr) {
		Rectangle allPill = {245, 154, 92, 34};
		Anim::Button(allPill, selectedBranchFilter == -1 ? Color{35, 105, 78, 255} : Color{232, 238, 233, 255}, uiMouse, true, 0.25f);
		DrawUiTextInRect("Tất cả CN", allPill, 11.5f, selectedBranchFilter == -1 ? RAYWHITE : Color{35, 55, 53, 255}, 0, 4.0f);

		const int maxVisBr = 4;
		int maxScroll = maxVal(0, branches.size() - maxVisBr);
		int scroll = clampVal(branchFilterScroll, 0, maxScroll);
		float startX = 345.0f;
		if (branches.size() > maxVisBr) {
			Anim::ArrowButton({345, 154, 24, 34}, Anim::ArrowDir::Left, uiMouse, scroll > 0, Color{35, 55, 53, 255});
			startX = 374.0f;
		}
		int shown = minVal(branches.size() - scroll, maxVisBr);
		float pillW = branches.size() > maxVisBr ? 72.0f : 86.0f;
		for (int b = 0; b < shown; ++b) {
			int bIdx = scroll + b;
			Rectangle bp = {startX + b * (pillW + 6.0f), 154.0f, pillW, 34.0f};
			bool active = (selectedBranchFilter == bIdx);
			Anim::Button(bp, active ? Color{35, 105, 78, 255} : Color{232, 238, 233, 255}, uiMouse, true, 0.25f);
			DrawUiTextInRect(branches[bIdx].getId().c_str(), bp, 11.5f, active ? RAYWHITE : Color{35, 55, 53, 255}, 0, 4.0f);
		}
		if (branches.size() > maxVisBr) {
			Anim::ArrowButton({startX + shown * (pillW + 6.0f), 154, 24, 34}, Anim::ArrowDir::Right, uiMouse, scroll < maxScroll, Color{35, 55, 53, 255});
		}
	}

	Vector<int> visibleIdx = buildVisibleAccountIndices(accounts, branches, currentUser);

	int tableY = 198;
	DrawRectangle(245, tableY, 985, 34, Color{232, 238, 233, 255});
	DrawUiText("MÃ NV", 265, tableY + 9, 12, Color{35, 55, 53, 255});
	DrawUiText("HỌ VÀ TÊN", 380, tableY + 9, 12, Color{35, 55, 53, 255});
	DrawUiText("TÀI KHOẢN", 575, tableY + 9, 12, Color{35, 55, 53, 255});
	DrawUiText("VAI TRÒ", 780, tableY + 9, 12, Color{35, 55, 53, 255});
	DrawUiText("CHI NHÁNH", 915, tableY + 9, 12, Color{35, 55, 53, 255});
	DrawUiText("THAO TÁC", 1080, tableY + 9, 12, Color{35, 55, 53, 255});

	const int visRows = 8;
	int total = visibleIdx.size();
	int maxScroll = maxVal(0, total - visRows);
	tableScrollOffset = clampVal(tableScrollOffset, 0, maxScroll);

	if (visibleIdx.empty()) {
		DrawRectangle(245, tableY + 38, 985, 76, RAYWHITE);
		DrawRectangleLines(245, tableY + 38, 985, 76, Color{230, 235, 230, 255});
		DrawUiTextCenterFitted("Không tìm thấy nhân sự phù hợp với bộ lọc / từ khoá tìm kiếm.", 737, tableY + 68, 900, 13, Color{104, 115, 108, 255});
	}

	int rowY = tableY + 38;
	for (int r = 0; r < visRows; ++r) {
		int pos = tableScrollOffset + r;
		if (pos >= total) break;
		const AccountRecord& acc = accounts[visibleIdx[pos]];

		Rectangle rowRec = {245, static_cast<float>(rowY), 985, 42};
		DrawRectangleRec(rowRec, (r % 2 == 0) ? RAYWHITE : Color{248, 250, 248, 255});
		DrawRectangleLines(245, rowY, 985, 42, Color{230, 235, 230, 255});

		Rectangle idBadge = {260, static_cast<float>(rowY + 8), 90, 26};
		DrawRectangleRounded(idBadge, 0.2f, 4, Color{238, 243, 240, 255});
		DrawUiTextInRect(acc.id.c_str(), idBadge, 12, Color{35, 55, 53, 255}, 0, 4.0f);

		DrawUiTextFitted(acc.name.c_str(), 380, rowY + 12, 180, 13, Color{45, 56, 50, 255});
		DrawUiTextFitted(acc.username.c_str(), 575, rowY + 12, 190, 13, Color{35, 105, 78, 255});

		Rectangle rolePill = {770, static_cast<float>(rowY + 8), 124, 26};
		Color roleCol = (acc.role == "ChainManager") ? Color{195, 65, 50, 255}
			: ((acc.role == "Manager") ? Color{180, 110, 40, 255} : Color{60, 95, 75, 255});
		const char* roleLabel = (acc.role == "ChainManager") ? "Giám đốc chuỗi"
			: ((acc.role == "Manager") ? "Quản lý" : "Nhân viên");
		DrawRectangleRounded(rolePill, 0.25f, 4, Color{238, 243, 240, 255});
		DrawUiTextInRect(roleLabel, rolePill, 11.5f, roleCol, 0, 4.0f);

		DrawUiTextFitted(acc.branchId.c_str(), 915, rowY + 12, 100, 13, Color{104, 115, 108, 255});

		Rectangle editBtn = {1050, static_cast<float>(rowY + 6), 84, 28};
		Rectangle delBtn = {1144, static_cast<float>(rowY + 6), 84, 28};
		Anim::Button(editBtn, Color{180, 110, 40, 255}, uiMouse, true, 0.2f);
		DrawUiTextInRect("Sửa", editBtn, 12, RAYWHITE, 0, 4.0f);

		bool canDelete = (acc.username != currentUser.getUsername() && acc.role != "ChainManager");
		Anim::Button(delBtn, Color{195, 65, 50, 255}, uiMouse, canDelete, 0.2f);
		DrawUiTextInRect("Xoá", delBtn, 12, RAYWHITE, 0, 4.0f);

		rowY += 46;
	}

	DrawVerticalScrollbar({1236, static_cast<float>(tableY + 38), 8, static_cast<float>(visRows * 46 - 4)},
		total, visRows, tableScrollOffset);

	if (isStaffModalOpen) {
		DrawRectangle(0, 0, 1280, 760, Color{0, 0, 0, 140});
		Rectangle modal = {380, 130, 520, 480};
		DrawRectangleRounded(modal, 0.05f, 8, RAYWHITE);
		DrawRectangleRoundedLines(modal, 0.05f, 8, Color{35, 105, 78, 255});

		const char* title = (staffModalMode == 0) ? "THÊM NHÂN SỰ MỚI" : "CHỈNH SỬA NHÂN SỰ";
		DrawUiTextFitted(title, modal.x + 30, modal.y + 26, 460, 19, Color{35, 55, 53, 255});

		DrawUiText("Họ và tên:", modal.x + 30, modal.y + 68, 12, Color{35, 55, 53, 255});
		Rectangle nameBox = {modal.x + 30, modal.y + 88, 460, 36};
		DrawUiInputBox(nameBox, inputStaffName, "Nhập họ và tên...", staffModalField == 0, rawMouse);

		DrawUiText("Tên tài khoản:", modal.x + 30, modal.y + 134, 12, Color{35, 55, 53, 255});
		Rectangle userBox = {modal.x + 30, modal.y + 154, 460, 36};
		DrawUiInputBox(userBox, inputStaffUsername, "Nhập tên tài khoản...", staffModalField == 1, rawMouse);

		DrawUiText(staffModalMode == 0 ? "Mật khẩu khởi tạo:" : "Mật khẩu mới (để trống nếu không đổi):",
			modal.x + 30, modal.y + 200, 12, Color{35, 55, 53, 255});
		Rectangle passBox = {modal.x + 30, modal.y + 220, 460, 36};
		DrawUiInputBox(passBox, inputStaffPassword, "Từ 4 ký tự trở lên...", staffModalField == 2, rawMouse);

		bool editingChainMgr = (staffModalMode == 1 && editingAccountIdx >= 0 &&
			editingAccountIdx < accounts.size() && accounts[editingAccountIdx].role == "ChainManager");

		if (isChainMgr && !editingChainMgr) {
			DrawUiText("Vai trò:", modal.x + 30, modal.y + 266, 12, Color{35, 55, 53, 255});
			Rectangle empPill = {modal.x + 30, modal.y + 286, 150, 32};
			Rectangle mgrPill = {modal.x + 190, modal.y + 286, 150, 32};
			Anim::Button(empPill, inputStaffRole == "Employee" ? Color{35, 105, 78, 255} : Color{232, 238, 233, 255}, rawMouse, true, 0.25f);
			DrawUiTextInRect("Nhân viên", empPill, 12, inputStaffRole == "Employee" ? RAYWHITE : Color{35, 55, 53, 255}, 0, 4.0f);
			Anim::Button(mgrPill, inputStaffRole == "Manager" ? Color{180, 110, 40, 255} : Color{232, 238, 233, 255}, rawMouse, true, 0.25f);
			DrawUiTextInRect("Quản lý chi nhánh", mgrPill, 12, inputStaffRole == "Manager" ? RAYWHITE : Color{35, 55, 53, 255}, 0, 4.0f);

			DrawUiText("Chi nhánh:", modal.x + 30, modal.y + 328, 12, Color{35, 55, 53, 255});
			const int maxVisBr = 4;
			int maxScroll = maxVal(0, branches.size() - maxVisBr);
			int scroll = clampVal(modalBranchScroll, 0, maxScroll);
			float bx = modal.x + 30.0f;
			if (branches.size() > maxVisBr) {
				Anim::ArrowButton({bx, modal.y + 348, 26, 30}, Anim::ArrowDir::Left, rawMouse, scroll > 0, Color{35, 55, 53, 255});
				bx += 32.0f;
			}
			int shown = minVal(branches.size() - scroll, maxVisBr);
			float pillW = branches.size() > maxVisBr ? 92.0f : 108.0f;
			for (int b = 0; b < shown; ++b) {
				int bIdx = scroll + b;
				Rectangle bp = {bx + b * (pillW + 8.0f), modal.y + 348, pillW, 30};
				bool active = (inputStaffBranchId == branches[bIdx].getId());
				Anim::Button(bp, active ? Color{35, 105, 78, 255} : Color{232, 238, 233, 255}, rawMouse, true, 0.25f);
				DrawUiTextInRect(branches[bIdx].getId().c_str(), bp, 12, active ? RAYWHITE : Color{35, 55, 53, 255}, 0, 4.0f);
			}
			if (branches.size() > maxVisBr) {
				Anim::ArrowButton({bx + shown * (pillW + 8.0f), modal.y + 348, 26, 30}, Anim::ArrowDir::Right, rawMouse, scroll < maxScroll, Color{35, 55, 53, 255});
			}
		} else {
			Rectangle scopeBadge = {modal.x + 30, modal.y + 286, 460, 40};
			DrawRectangleRounded(scopeBadge, 0.2f, 4, Color{238, 243, 240, 255});
			String scopeNote = editingChainMgr
				? String("Vai trò: Giám đốc chuỗi (Toàn hệ thống)")
				: (String("Chi nhánh trực thuộc: ") + currentUser.getBranchId());
			DrawUiTextInRect(scopeNote.c_str(), scopeBadge, 12.5f, Color{35, 105, 78, 255}, -1, 12.0f);
		}

		Rectangle saveBtn = {modal.x + 30, modal.y + 415, 220, 42};
		Rectangle cancelBtn = {modal.x + 270, modal.y + 415, 220, 42};
		Anim::Button(saveBtn, Color{35, 105, 78, 255}, rawMouse, true, 0.2f);
		DrawUiTextInRect("LƯU TÀI KHOẢN", saveBtn, 13, RAYWHITE, 0, 8.0f);
		Anim::Button(cancelBtn, Color{150, 160, 152, 255}, rawMouse, true, 0.2f);
		DrawUiTextInRect("HUỶ BỎ", cancelBtn, 13, RAYWHITE, 0, 8.0f);
	}
}

void StaffManagementUI::drawChangePassModal(Vector2 mouse, const Employee& currentUser) {
	if (!isChangePassModalOpen) return;

	DrawRectangle(0, 0, 1280, 760, Color{0, 0, 0, 140});
	Rectangle modal = {400, 180, 480, 370};
	DrawRectangleRounded(modal, 0.05f, 8, RAYWHITE);
	DrawRectangleRoundedLines(modal, 0.05f, 8, Color{35, 105, 78, 255});

	DrawUiTextFitted("ĐỔI MẬT KHẨU TÀI KHOẢN", modal.x + 30, modal.y + 24, 420, 18, Color{35, 55, 53, 255});
	String userDesc = String("Tài khoản hiện tại: ") + currentUser.getUsername() + " (" + currentUser.getName() + ")";
	DrawUiTextFitted(userDesc.c_str(), modal.x + 30, modal.y + 48, 420, 12, Color{104, 115, 108, 255});

	DrawUiText("Mật khẩu hiện tại:", modal.x + 30, modal.y + 74, 12, Color{35, 55, 53, 255});
	Rectangle oldBox = {modal.x + 30, modal.y + 94, 420, 36};
	DrawUiInputBox(oldBox, inputOldPassword, "Nhập mật khẩu hiện tại...", changePassField == 0, mouse, true);

	DrawUiText("Mật khẩu mới:", modal.x + 30, modal.y + 142, 12, Color{35, 55, 53, 255});
	Rectangle newBox = {modal.x + 30, modal.y + 162, 420, 36};
	DrawUiInputBox(newBox, inputNewPassword, "Nhập mật khẩu mới (ít nhất 4 ký tự)...", changePassField == 1, mouse, true);

	DrawUiText("Xác nhận mật khẩu mới:", modal.x + 30, modal.y + 210, 12, Color{35, 55, 53, 255});
	Rectangle confBox = {modal.x + 30, modal.y + 230, 420, 36};
	DrawUiInputBox(confBox, inputConfirmPassword, "Nhập lại mật khẩu mới...", changePassField == 2, mouse, true);

	Rectangle saveBtn = {modal.x + 30, modal.y + 295, 200, 42};
	Rectangle cancelBtn = {modal.x + 250, modal.y + 295, 200, 42};
	Anim::Button(saveBtn, Color{35, 105, 78, 255}, mouse, true, 0.2f);
	DrawUiTextInRect("LƯU MẬT KHẨU", saveBtn, 13, RAYWHITE, 0, 8.0f);
	Anim::Button(cancelBtn, Color{150, 160, 152, 255}, mouse, true, 0.2f);
	DrawUiTextInRect("HUỶ BỎ", cancelBtn, 13, RAYWHITE, 0, 8.0f);
}
