#include "OrderHistoryUI.h"
#include "UIAnim.h"
#include "UIFont.h"
#include "../services/SearchUtils.h"

#include <cmath>

namespace {
const Color darkGreen{35, 55, 53, 255};
const Color green{35, 105, 78, 255};
const Color muted{104, 115, 108, 255};
const Color amber{180, 110, 40, 255};
const Color panel = RAYWHITE;
const Color panelAlt{248, 250, 248, 255};
} // namespace

void OrderHistoryUI::resetState() {
	searchQuery.clear();
	isSearchFocused = false;
	statusFilter = 0;
	branchFilter = -1;
	branchFilterScroll = 0;
	tableScrollOffset = 0;
	selectedOrderId = -1;
}

String OrderHistoryUI::formatOrderItems(const Order& order, const Vector<Product>& products, const MenuLookup& menuLookup) {
	if (order.items.empty()) return "Không có món";
	String summary;
	for (int i = 0; i < order.items.size(); ++i) {
		if (i > 0) summary += ", ";
		const OrderItem& it = order.items[i];
		String dishName = it.productCode;
		const MenuItem* mItem = menuLookup.find(it.productCode);
		if (mItem) {
			dishName = mItem->name;
		} else {
			for (int p = 0; p < products.size(); ++p) {
				if (products[p].code == it.productCode) {
					dishName = products[p].name;
					break;
				}
			}
		}
		summary += toString(it.quantity) + "x " + dishName;
	}
	return summary;
}

Vector<int> OrderHistoryUI::buildFilteredOrderIndices(const Vector<Order>& orders, const Vector<Branch>& branches,
	const Vector<Product>& products, const MenuLookup& menuLookup, const Employee& currentUser) const {
	Vector<int> result;
	bool isChainMgr = currentUser.canManageAllBranches();

	const Branch* targetBranch = nullptr;
	if (!isChainMgr) {
		for (int b = 0; b < branches.size(); ++b) {
			if (branches[b].getId() == currentUser.getBranchId()) {
				targetBranch = &branches[b];
				break;
			}
		}
	} else if (branchFilter >= 0 && branchFilter < branches.size()) {
		targetBranch = &branches[branchFilter];
	}

	// Duyệt từ đơn mới nhất về đơn cũ nhất
	for (int i = orders.size() - 1; i >= 0; --i) {
		const Order& ord = orders[i];
		if (targetBranch && !DataManager::matchBranch(ord.branch, *targetBranch)) {
			continue;
		}
		if (statusFilter == 1 && ord.status != "pending") continue;
		if (statusFilter == 2 && ord.status != "completed") continue;

		if (!searchQuery.empty()) {
			String custLabel = (ord.customerId.empty() || ord.customerId == "KIOSK") ? String("Khách lẻ") : ord.customerId;
			String itemsText = formatOrderItems(ord, products, menuLookup);
			String statusVi = (ord.status == "pending") ? "Chờ xử lý" : "Đã hoàn tất";
			String searchable = ord.orderId + " " + custLabel + " " + ord.branch + " " + itemsText + " " + statusVi;
			if (!SearchUtils::matchesQuery(searchable, searchQuery)) {
				continue;
			}
		}
		result.push_back(i);
	}
	return result;
}

void OrderHistoryUI::handleScroll(Vector2 mouse, float wheel, const Vector<Order>& orders,
	const Vector<Branch>& branches, const Vector<Product>& products,
	const MenuLookup& menuLookup, const Employee& currentUser) {
	if (std::fabs(wheel) <= 0.01f) return;
	int step = (wheel > 0) ? -1 : 1;
	bool isChainMgr = currentUser.canManageAllBranches();

	if (isChainMgr && CheckCollisionPointRec(mouse, {245, 190, 1000, 34})) {
		int maxBrScroll = maxVal(0, branches.size() - 4);
		branchFilterScroll = clampVal(branchFilterScroll + step, 0, maxBrScroll);
		return;
	}

	Vector<int> filtered = buildFilteredOrderIndices(orders, branches, products, menuLookup, currentUser);
	int visRows = isChainMgr ? 8 : 9;
	int maxScroll = maxVal(0, filtered.size() - visRows);
	tableScrollOffset = clampVal(tableScrollOffset + step, 0, maxScroll);
}

void OrderHistoryUI::handleInput(int keyPress, int charPressed) {
	if (!isSearchFocused) return;
	if (keyPress == KEY_ESCAPE) {
		if (!searchQuery.empty()) {
			searchQuery.clear();
			tableScrollOffset = 0;
		} else {
			isSearchFocused = false;
		}
		return;
	}
	if (keyPress == KEY_BACKSPACE && !searchQuery.empty()) {
		PopUtf8Char(searchQuery);
		tableScrollOffset = 0;
	}
	if (charPressed >= 32) {
		AppendUtf8Codepoint(searchQuery, charPressed, 40);
		tableScrollOffset = 0;
	}
}

bool OrderHistoryUI::handleClick(Vector2 mouse, Vector<Order>& orders, OrderQueue& orderQueue,
	const Vector<Branch>& branches, const Vector<Product>& products, const MenuLookup& menuLookup,
	const Employee& currentUser, String& statusMessage, int& statusVersion) {
	bool isChainMgr = currentUser.canManageAllBranches();

	if (HandleSearchBoxClick({580, 148, 665, 34}, searchQuery, isSearchFocused, mouse)) {
		tableScrollOffset = 0;
		return false;
	}

	if (CheckCollisionPointRec(mouse, {245, 148, 92, 34})) { statusFilter = 0; tableScrollOffset = 0; return false; }
	if (CheckCollisionPointRec(mouse, {345, 148, 110, 34})) { statusFilter = 1; tableScrollOffset = 0; return false; }
	if (CheckCollisionPointRec(mouse, {463, 148, 105, 34})) { statusFilter = 2; tableScrollOffset = 0; return false; }

	if (isChainMgr && !branches.empty()) {
		if (CheckCollisionPointRec(mouse, {325, 192, 96, 28})) {
			branchFilter = -1;
			tableScrollOffset = 0;
			return false;
		}
		const int maxVisBr = 4;
		int maxScroll = maxVal(0, branches.size() - maxVisBr);
		branchFilterScroll = clampVal(branchFilterScroll, 0, maxScroll);
		float startX = 430.0f;
		if (branches.size() > maxVisBr) {
			if (CheckCollisionPointRec(mouse, {430, 192, 26, 28})) {
				branchFilterScroll = maxVal(0, branchFilterScroll - 1);
				return false;
			}
			startX = 462.0f;
		}
		int shown = minVal(branches.size() - branchFilterScroll, maxVisBr);
		float pillW = branches.size() > maxVisBr ? 180.0f : 196.0f;
		for (int b = 0; b < shown; ++b) {
			int bIdx = branchFilterScroll + b;
			if (CheckCollisionPointRec(mouse, {startX + b * (pillW + 8.0f), 192, pillW, 28})) {
				branchFilter = bIdx;
				tableScrollOffset = 0;
				return false;
			}
		}
		if (branches.size() > maxVisBr &&
			CheckCollisionPointRec(mouse, {startX + shown * (pillW + 8.0f), 192, 26, 28})) {
			branchFilterScroll = minVal(maxScroll, branchFilterScroll + 1);
			return false;
		}
	}

	Vector<int> filtered = buildFilteredOrderIndices(orders, branches, products, menuLookup, currentUser);
	int visRows = isChainMgr ? 8 : 9;
	int maxScroll = maxVal(0, filtered.size() - visRows);
	tableScrollOffset = clampVal(tableScrollOffset, 0, maxScroll);

	int tableY = isChainMgr ? 230 : 194;
	int rowY = tableY + 38;
	for (int r = 0; r < visRows; ++r) {
		int fPos = tableScrollOffset + r;
		if (fPos >= filtered.size()) break;
		int ordIdx = filtered[fPos];
		Order& ord = orders[ordIdx];

		Rectangle actionRec = {1082, static_cast<float>(rowY + 8), 134, 28};
		if (ord.status == "pending" && CheckCollisionPointRec(mouse, actionRec)) {
			ord.status = "completed";
			selectedOrderId = ord.id;

			// Đồng bộ lại hàng đợi OrderQueue sau khi duyệt đơn từ màn hình Lịch sử
			orderQueue.clear();
			const Branch* userBranch = nullptr;
			if (!isChainMgr) {
				for (int b = 0; b < branches.size(); ++b) {
					if (branches[b].getId() == currentUser.getBranchId()) {
						userBranch = &branches[b];
						break;
					}
				}
			}
			for (int k = 0; k < orders.size(); ++k) {
				if (orders[k].status != "pending") continue;
				if (isChainMgr || (userBranch && DataManager::matchBranch(orders[k].branch, *userBranch))) {
					orderQueue.push(orders[k]);
				}
			}

			DataManager::saveOrders(orders);
			statusVersion++;
			statusMessage = String("Đã hoàn tất đơn hàng #") + ord.orderId + "!";
			return true;
		}

		Rectangle rowRec = {245, static_cast<float>(rowY), 985, 44};
		if (CheckCollisionPointRec(mouse, rowRec)) {
			selectedOrderId = ord.id;
			return false;
		}
		rowY += 45;
	}
	return false;
}

void OrderHistoryUI::draw(Vector2 uiMouse, Vector2 rawMouse, const Vector<Order>& orders,
	const Vector<Branch>& branches, const Vector<Product>& products,
	const MenuLookup& menuLookup, const Employee& currentUser) {
	bool isChainMgr = currentUser.canManageAllBranches();

	Vector<int> filtered = buildFilteredOrderIndices(orders, branches, products, menuLookup, currentUser);
	int pendingCount = 0;
	for (int i = 0; i < filtered.size(); ++i) {
		if (orders[filtered[i]].status == "pending") ++pendingCount;
	}
	int completedCount = filtered.size() - pendingCount;

	DrawUiText("Lịch Sử Đơn Hàng", 245, 104, 24, darkGreen);

	String summaryStats = String("Tổng: ") + toString(filtered.size()) + " đơn  •  Chờ xử lý: " +
		toString(pendingCount) + "  •  Đã hoàn tất: " + toString(completedCount);
	DrawUiTextRight(summaryStats.c_str(), 1245, 114, 12.5f, muted);

	auto drawFilterPill = [&](Rectangle bounds, const char* label, bool active) {
		Color base = active ? green : Color{232, 238, 233, 255};
		Color hover = active ? BrightenColor(green, 15) : Color{216, 228, 220, 255};
		Rectangle v = Anim::Button(bounds, base, hover, uiMouse, true, 0.25f, !active);
		DrawUiTextInRect(label, v, 12.5f, active ? RAYWHITE : darkGreen, 0, 6.0f);
	};

	drawFilterPill({245, 148, 92, 34}, "Tất cả", statusFilter == 0);
	drawFilterPill({345, 148, 110, 34}, "Chờ xử lý", statusFilter == 1);
	drawFilterPill({463, 148, 105, 34}, "Hoàn tất", statusFilter == 2);

	DrawUiSearchBox({580, 148, 665, 34}, searchQuery, "Tìm theo mã đơn, SĐT khách, món ăn...", isSearchFocused, rawMouse);

	if (isChainMgr && !branches.empty()) {
		DrawUiText("Chi nhánh:", 245, 198, 12.5f, darkGreen);
		drawFilterPill({325, 192, 96, 28}, "Tất cả CN", branchFilter == -1);

		const int maxVisBr = 4;
		int maxScroll = maxVal(0, branches.size() - maxVisBr);
		int scroll = clampVal(branchFilterScroll, 0, maxScroll);
		float startX = 430.0f;
		if (branches.size() > maxVisBr) {
			Anim::ArrowButton({430, 192, 26, 28}, Anim::ArrowDir::Left, uiMouse, scroll > 0, darkGreen);
			startX = 462.0f;
		}
		int shown = minVal(branches.size() - scroll, maxVisBr);
		float pillW = branches.size() > maxVisBr ? 180.0f : 196.0f;
		for (int b = 0; b < shown; ++b) {
			int bIdx = scroll + b;
			drawFilterPill({startX + b * (pillW + 8.0f), 192, pillW, 28}, branches[bIdx].getName().c_str(), branchFilter == bIdx);
		}
		if (branches.size() > maxVisBr) {
			Anim::ArrowButton({startX + shown * (pillW + 8.0f), 192, 26, 28}, Anim::ArrowDir::Right, uiMouse, scroll < maxScroll, darkGreen);
		}
	}

	int tableY = isChainMgr ? 230 : 194;
	int visRows = isChainMgr ? 8 : 9;
	int total = filtered.size();
	int maxScroll = maxVal(0, total - visRows);
	tableScrollOffset = clampVal(tableScrollOffset, 0, maxScroll);

	DrawRectangle(245, tableY, 985, 34, Color{232, 238, 233, 255});
	DrawUiText("MÃ ĐƠN", 260, tableY + 9, 12, darkGreen);
	DrawUiText("CHI NHÁNH", 360, tableY + 9, 12, darkGreen);
	DrawUiText("KHÁCH HÀNG", 535, tableY + 9, 12, darkGreen);
	DrawUiText("CHI TIẾT MÓN", 672, tableY + 9, 12, darkGreen);
	DrawUiText("TỔNG TIỀN", 955, tableY + 9, 12, darkGreen);
	DrawUiText("TRẠNG THÁI", 1095, tableY + 9, 12, darkGreen);

	if (filtered.empty()) {
		DrawRectangle(245, tableY + 38, 985, 80, panel);
		DrawRectangleLines(245, tableY + 38, 985, 80, Color{230, 235, 230, 255});
		DrawUiTextCenterFitted("Chưa có đơn hàng nào phù hợp với bộ lọc.", 737, tableY + 70, 880, 13, muted);
	}

	const Order* activeDetailOrder = nullptr;
	for (int i = 0; i < filtered.size(); ++i) {
		if (orders[filtered[i]].id == selectedOrderId) {
			activeDetailOrder = &orders[filtered[i]];
			break;
		}
	}
	if (!activeDetailOrder && !filtered.empty()) {
		activeDetailOrder = &orders[filtered[0]];
	}

	int rowY = tableY + 38;
	for (int r = 0; r < visRows; ++r) {
		int fPos = tableScrollOffset + r;
		if (fPos >= total) break;
		const Order& ord = orders[filtered[fPos]];
		bool isSelected = activeDetailOrder && (ord.id == activeDetailOrder->id);
		bool isPending = (ord.status == "pending");

		Rectangle rowRec = {245, static_cast<float>(rowY), 985, 44};
		bool hovered = CheckCollisionPointRec(uiMouse, rowRec);
		Color rowBg = isSelected ? Color{236, 245, 239, 255}
			: (hovered ? Color{243, 248, 244, 255} : ((fPos % 2 == 0) ? panel : panelAlt));
		DrawRectangleRec(rowRec, rowBg);
		DrawRectangleLines(245, rowY, 985, 44, isSelected ? Color{175, 208, 188, 255} : Color{230, 235, 230, 255});

		Rectangle codeBadge = {258, static_cast<float>(rowY + 9), 90, 26};
		DrawRectangleRounded(codeBadge, 0.2f, 4, Color{238, 243, 240, 255});
		DrawUiTextInRect((String("#") + ord.orderId).c_str(), codeBadge, 12, darkGreen, 0, 4.0f);

		DrawUiTextFitted(ord.branch.c_str(), 360, rowY + 13, 165, 12.5f, darkGreen);

		String custLabel = (ord.customerId.empty() || ord.customerId == "KIOSK") ? String("Khách lẻ") : ord.customerId;
		DrawUiTextFitted(custLabel.c_str(), 535, rowY + 13, 128, 12.5f,
			custLabel == "Khách lẻ" ? muted : Color{35, 105, 78, 255});

		String itemsSummary = formatOrderItems(ord, products, menuLookup);
		DrawUiTextFitted(itemsSummary.c_str(), 672, rowY + 13, 272, 12.5f, Color{45, 56, 50, 255});

		DrawUiTextFitted(DataManager::formatCurrency(ord.total).c_str(), 955, rowY + 13, 118, 13, green);

		Rectangle statusRec = {1082, static_cast<float>(rowY + 8), 134, 28};
		if (isPending) {
			Rectangle btnV = Anim::Button(statusRec, amber, BrightenColor(amber, 16), uiMouse, true, 0.25f);
			DrawUiTextInRect("Duyệt hoàn tất", btnV, 11.5f, RAYWHITE, 0, 6.0f);
		} else {
			DrawRectangleRounded(statusRec, 0.25f, 4, Color{232, 245, 238, 255});
			DrawUiTextInRect("Đã hoàn tất", statusRec, 11.5f, green, 0, 6.0f);
		}

		rowY += 45;
	}

	DrawVerticalScrollbar({1236, static_cast<float>(tableY + 38), 8, static_cast<float>(visRows * 45 - 2)},
		total, visRows, tableScrollOffset);

	if (activeDetailOrder) {
		Rectangle detailBar = {245, 676, 985, 36};
		DrawRectangleRounded(detailBar, 0.2f, 4, Color{238, 243, 239, 255});
		DrawRectangleRoundedLines(detailBar, 0.2f, 4, Color{215, 226, 218, 255});
		String custLabel = (activeDetailOrder->customerId.empty() || activeDetailOrder->customerId == "KIOSK")
			? String("Khách lẻ") : (String("SĐT: ") + activeDetailOrder->customerId);
		String fullDetail = String("Chi tiết #") + activeDetailOrder->orderId + " (" + custLabel + "  •  " +
			activeDetailOrder->branch + "): " + formatOrderItems(*activeDetailOrder, products, menuLookup) +
			"  —  " + DataManager::formatCurrency(activeDetailOrder->total);
		DrawUiTextInRect(fullDetail.c_str(), detailBar, 12, darkGreen, -1, 14.0f);
	}
}
