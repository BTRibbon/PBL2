#pragma once

#include "../datastructures/String.h"
#include "../datastructures/Vector.h"
#include "Employee.h"

struct AccountRecord {
	String id;
	String username;
	String name;
	String role;
	String branchId;
	String password;
	Employee* user = nullptr;

	AccountRecord() = default;
	AccountRecord(const String& accId, const String& accUser, const String& accName,
		const String& accRole, const String& accBranch, const String& accPassword,
		Employee* empPtr = nullptr)
		: id(accId), username(accUser), name(accName), role(accRole),
		  branchId(accBranch), password(accPassword), user(empPtr) {}
};
