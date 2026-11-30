#pragma once

#include "raylib.h"
#include "../datastructures/MenuLookup.h"
#include "../datastructures/OrderQueue.h"
#include "../datastructures/String.h"
#include "../datastructures/Vector.h"
#include "../models/Branch.h"
#include "../models/Employee.h"
#include "../models/Order.h"
#include "../services/DataManager.h"

// Giao diện Tab 1: Lịch sử đơn hàng (Mọi vai trò nhân sự đều được xem)
class OrderHistoryUI {
private:
	String searchQuery;
	bool isSearchFocused = false;
	int statusFilter = 0;   // 0: Tất cả, 1: Chờ xử lý, 2: Hoàn tất
	int branchFilter = -1;  // -1: Tất cả CN (chỉ Giám đốc chuỗi)
	int branchFilterScroll = 0;
	int tableScrollOffset = 0;
	int selectedOrderId = -1;

	static String formatOrderItems(const Order& order, const Vector<Product>& products, const MenuLookup& menuLookup);
	Vector<int> buildFilteredOrderIndices(const Vector<Order>& orders, const Vector<Branch>& branches,
		const Vector<Product>& products, const MenuLookup& menuLookup, const Employee& currentUser) const;

public:
	OrderHistoryUI() = default;

	void resetState();
	bool isInputFocused() const { return isSearchFocused; }

	void handleScroll(Vector2 mouse, float wheel, const Vector<Order>& orders, const Vector<Branch>& branches,
		const Vector<Product>& products, const MenuLookup& menuLookup, const Employee& currentUser);
	void handleInput(int keyPress, int charPressed);
	bool handleClick(Vector2 mouse, Vector<Order>& orders, OrderQueue& orderQueue,
		const Vector<Branch>& branches, const Vector<Product>& products, const MenuLookup& menuLookup,
		const Employee& currentUser, String& statusMessage, int& statusVersion);

	void draw(Vector2 uiMouse, Vector2 rawMouse, const Vector<Order>& orders,
		const Vector<Branch>& branches, const Vector<Product>& products,
		const MenuLookup& menuLookup, const Employee& currentUser);
};
