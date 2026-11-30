#include "SearchUtils.h"

#include <cctype>

namespace SearchUtils {

int decodeNextUtf8(const String& text, std::size_t& index) {
	if (index >= text.size()) return 0;

	unsigned char b0 = static_cast<unsigned char>(text[index++]);
	if (b0 < 0x80) {
		return static_cast<int>(b0);
	}
	if ((b0 & 0xE0) == 0xC0 && index < text.size()) {
		unsigned char b1 = static_cast<unsigned char>(text[index]);
		if ((b1 & 0xC0) == 0x80) {
			++index;
			return ((b0 & 0x1F) << 6) | (b1 & 0x3F);
		}
	} else if ((b0 & 0xF0) == 0xE0 && index + 1 < text.size()) {
		unsigned char b1 = static_cast<unsigned char>(text[index]);
		unsigned char b2 = static_cast<unsigned char>(text[index + 1]);
		if ((b1 & 0xC0) == 0x80 && (b2 & 0xC0) == 0x80) {
			index += 2;
			return ((b0 & 0x0F) << 12) | ((b1 & 0x3F) << 6) | (b2 & 0x3F);
		}
	} else if ((b0 & 0xF8) == 0xF0 && index + 2 < text.size()) {
		unsigned char b1 = static_cast<unsigned char>(text[index]);
		unsigned char b2 = static_cast<unsigned char>(text[index + 1]);
		unsigned char b3 = static_cast<unsigned char>(text[index + 2]);
		if ((b1 & 0xC0) == 0x80 && (b2 & 0xC0) == 0x80 && (b3 & 0xC0) == 0x80) {
			index += 3;
			return ((b0 & 0x07) << 18) | ((b1 & 0x3F) << 12) | ((b2 & 0x3F) << 6) | (b3 & 0x3F);
		}
	}
	return static_cast<int>(b0);
}

char foldVietnameseCodepoint(int cp) {
	// Bỏ qua các dấu thanh tổ hợp Unicode (NFD Combining Diacritical Marks)
	if (cp >= 0x0300 && cp <= 0x036F) {
		return '\0';
	}

	// Ký tự ASCII chuẩn
	if (cp >= 'A' && cp <= 'Z') {
		return static_cast<char>(cp - 'A' + 'a');
	}
	if (cp < 0x80) {
		return static_cast<char>(cp);
	}

	switch (cp) {
	// Nhóm chữ A: à á â ã ä å ă ą ạ ả ấ ầ ẩ ẫ ậ ắ ằ ẳ ẵ ặ (cả HOA & thường)
	case 0x00C0: case 0x00C1: case 0x00C2: case 0x00C3: case 0x00C4: case 0x00C5:
	case 0x00E0: case 0x00E1: case 0x00E2: case 0x00E3: case 0x00E4: case 0x00E5:
	case 0x0102: case 0x0103:
	case 0x1EA0: case 0x1EA1: case 0x1EA2: case 0x1EA3: case 0x1EA4: case 0x1EA5:
	case 0x1EA6: case 0x1EA7: case 0x1EA8: case 0x1EA9: case 0x1EAA: case 0x1EAB:
	case 0x1EAC: case 0x1EAD: case 0x1EAE: case 0x1EAF: case 0x1EB0: case 0x1EB1:
	case 0x1EB2: case 0x1EB3: case 0x1EB4: case 0x1EB5: case 0x1EB6: case 0x1EB7:
		return 'a';

	// Nhóm chữ D: Đ, đ
	case 0x0110: case 0x0111: case 0x00D0:
		return 'd';

	// Nhóm chữ E: è é ê ë ẹ ẻ ẽ ế ề ể ễ ệ (cả HOA & thường)
	case 0x00C8: case 0x00C9: case 0x00CA: case 0x00CB:
	case 0x00E8: case 0x00E9: case 0x00EA: case 0x00EB:
	case 0x1EB8: case 0x1EB9: case 0x1EBA: case 0x1EBB: case 0x1EBC: case 0x1EBD:
	case 0x1EBE: case 0x1EBF: case 0x1EC0: case 0x1EC1: case 0x1EC2: case 0x1EC3:
	case 0x1EC4: case 0x1EC5: case 0x1EC6: case 0x1EC7:
		return 'e';

	// Nhóm chữ I: ì í î ï ĩ ỉ ị (cả HOA & thường)
	case 0x00CC: case 0x00CD: case 0x00CE: case 0x00CF:
	case 0x00EC: case 0x00ED: case 0x00EE: case 0x00EF:
	case 0x0128: case 0x0129:
	case 0x1EC8: case 0x1EC9: case 0x1ECA: case 0x1ECB:
		return 'i';

	// Nhóm chữ O: ò ó ô õ ö ơ ọ ỏ ố ồ ổ ỗ ộ ớ ờ ở ỡ ợ (cả HOA & thường)
	case 0x00D2: case 0x00D3: case 0x00D4: case 0x00D5: case 0x00D6:
	case 0x00F2: case 0x00F3: case 0x00F4: case 0x00F5: case 0x00F6:
	case 0x01A0: case 0x01A1:
	case 0x1ECC: case 0x1ECD: case 0x1ECE: case 0x1ECF: case 0x1ED0: case 0x1ED1:
	case 0x1ED2: case 0x1ED3: case 0x1ED4: case 0x1ED5: case 0x1ED6: case 0x1ED7:
	case 0x1ED8: case 0x1ED9: case 0x1EDA: case 0x1EDB: case 0x1EDC: case 0x1EDD:
	case 0x1EDE: case 0x1EDF: case 0x1EE0: case 0x1EE1: case 0x1EE2: case 0x1EE3:
		return 'o';

	// Nhóm chữ U: ù ú û ü ũ ư ụ ủ ứ ừ ử ữ ự (cả HOA & thường)
	case 0x00D9: case 0x00DA: case 0x00DB: case 0x00DC:
	case 0x00F9: case 0x00FA: case 0x00FB: case 0x00FC:
	case 0x0168: case 0x0169: case 0x01AF: case 0x01B0:
	case 0x1EE4: case 0x1EE5: case 0x1EE6: case 0x1EE7: case 0x1EE8: case 0x1EE9:
	case 0x1EEA: case 0x1EEB: case 0x1EEC: case 0x1EED: case 0x1EEE: case 0x1EEF:
	case 0x1EF0: case 0x1EF1:
		return 'u';

	// Nhóm chữ Y: ý ỳ ỷ ỹ ỵ (cả HOA & thường)
	case 0x00DD: case 0x00FD: case 0x00FF:
	case 0x1EF2: case 0x1EF3: case 0x1EF4: case 0x1EF5:
	case 0x1EF6: case 0x1EF7: case 0x1EF8: case 0x1EF9:
		return 'y';

	default:
		// Khoảng trắng đặc biệt Unicode -> khoảng trắng thường
		if (cp == 0x00A0 || (cp >= 0x2000 && cp <= 0x200B)) {
			return ' ';
		}
		return ' ';
	}
}

String normalizeText(const String& raw) {
	String out;
	out.reserve(raw.size());

	std::size_t idx = 0;
	bool prevWasSpace = true; // Bỏ qua khoảng trắng ở đầu chuỗi

	while (idx < raw.size()) {
		int cp = decodeNextUtf8(raw, idx);
		char folded = foldVietnameseCodepoint(cp);
		if (folded == '\0') {
			continue;
		}
		if (folded == ' ' || folded == '\t' || folded == '\n' || folded == '\r') {
			if (!prevWasSpace) {
				out.push_back(' ');
				prevWasSpace = true;
			}
		} else {
			out.push_back(folded);
			prevWasSpace = false;
		}
	}

	// Xoá khoảng trắng thừa ở cuối chuỗi (nếu có)
	if (!out.empty() && out.back() == ' ') {
		out.pop_back();
	}
	return out;
}

String trimWhitespace(const String& raw) {
	std::size_t start = 0;
	while (start < raw.size() &&
		(raw[start] == ' ' || raw[start] == '\t' || raw[start] == '\n' || raw[start] == '\r')) {
		++start;
	}
	std::size_t end = raw.size();
	while (end > start &&
		(raw[end - 1] == ' ' || raw[end - 1] == '\t' || raw[end - 1] == '\n' || raw[end - 1] == '\r')) {
		--end;
	}
	return raw.substr(start, end - start);
}

bool matchesQuery(const String& target, const String& query) {
	String normQuery = normalizeText(query);
	if (normQuery.empty()) {
		return true; // Truy vấn rỗng hoặc chỉ toàn dấu cách -> hiển thị toàn bộ
	}

	String normTarget = normalizeText(target);
	if (normTarget.empty()) {
		return false;
	}

	// Tách truy vấn thành các từ đơn (token) và kiểm tra mọi từ đều nằm trong văn bản đích
	std::size_t pos = 0;
	while (pos < normQuery.size()) {
		std::size_t nextSpace = normQuery.find(' ', pos);
		String token = (nextSpace == String::npos)
			? normQuery.substr(pos)
			: normQuery.substr(pos, nextSpace - pos);

		if (!token.empty() && normTarget.find(token) == String::npos) {
			return false;
		}
		if (nextSpace == String::npos) break;
		pos = nextSpace + 1;
	}
	return true;
}

bool isValidOptionalPhone(const String& phone) {
	String trimmed = trimWhitespace(phone);
	if (trimmed.empty()) return true;
	if (trimmed.size() < 9 || trimmed.size() > 11) return false;
	if (trimmed[0] != '0') return false;
	for (std::size_t i = 0; i < trimmed.size(); ++i) {
		if (!std::isdigit(static_cast<unsigned char>(trimmed[i]))) {
			return false;
		}
	}
	return true;
}

} // namespace SearchUtils
