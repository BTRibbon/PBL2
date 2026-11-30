#include "Timekeeping.h"

Timekeeping::Timekeeping(const String& employee) : employeeId(employee) {}

String Timekeeping::getEmployeeId() const { return employeeId; }

void Timekeeping::addRecord(const AttendanceRecord& record) {
	if (record.employeeId == employeeId) {
		AttendanceRecord normalized = record;
		if (normalized.checkOut.empty()) {
			normalized.isPresent = false;
		}
		records.push_back(normalized);
	}
}

String Timekeeping::getActiveShiftId() const {
	for (int i = records.size() - 1; i >= 0; --i) {
		if (records[i].checkOut.empty()) {
			return records[i].scheduleId;
		}
	}
	return String();
}

bool Timekeeping::hasRecordForShift(const String& scheduleId) const {
	for (int i = 0; i < records.size(); ++i) {
		if (records[i].scheduleId == scheduleId) return true;
	}
	return false;
}

bool Timekeeping::hasCompletedShiftOnDate(const String& scheduleId, const String& datePrefix) const {
	for (int i = 0; i < records.size(); ++i) {
		if (records[i].scheduleId == scheduleId && !records[i].checkOut.empty()) {
			if (datePrefix.empty() || records[i].checkIn.startsWith(datePrefix.c_str())) {
				return true;
			}
		}
	}
	return false;
}

bool Timekeeping::checkIn(const String& scheduleId, const String& timestamp) {
	if (scheduleId.empty()) return false;
	// Không cho phép vào ca mới khi đang có ca chưa check-out
	if (!getActiveShiftId().empty()) {
		return false;
	}
	// Không cho phép check-in trùng lại ca đã hoàn tất trong cùng ngày
	String datePrefix = timestamp.size() >= 10 ? timestamp.substr(0, 10) : String();
	if (hasCompletedShiftOnDate(scheduleId, datePrefix)) {
		return false;
	}
	records.push_back(AttendanceRecord(scheduleId, employeeId, timestamp, "", false));
	return true;
}

bool Timekeeping::checkOut(const String& scheduleId, const String& timestamp) {
	for (int i = records.size() - 1; i >= 0; --i) {
		if (records[i].checkOut.empty() &&
			(scheduleId.empty() || records[i].scheduleId == scheduleId)) {
			records[i].checkOut = timestamp;
			records[i].isPresent = true;
			return true;
		}
	}
	return false;
}

const Vector<AttendanceRecord>& Timekeeping::getRecords() const { return records; }
