#pragma once

#include "../datastructures/String.h"
#include "../datastructures/Vector.h"

// Bộ công cụ chuẩn hoá tiếng Việt UTF-8 & Tìm kiếm thông minh (Token-based Search)
// Thiết kế tường minh, dễ đọc hiểu cho đồ án PBL2:
//   1. Giải mã từng ký tự UTF-8 sang mã Unicode (Codepoint).
//   2. Bỏ dấu tiếng Việt (NFC & NFD) và đưa chữ HOA (kể cả Á, Đ, Ơ, Ư...) về chữ thường a-z.
//   3. Cắt khoảng trắng thừa đầu/cuối và tách từ khoá theo từng từ (token).
//   4. Khớp kết quả khi MỌI từ trong câu truy vấn đều xuất hiện trong văn bản đích.
namespace SearchUtils {

// Giải mã 1 ký tự UTF-8 tiếp theo từ chuỗi và tăng vị trí con trỏ index
int decodeNextUtf8(const String& text, std::size_t& index);

// Chuyển 1 mã Unicode (tiếng Việt có dấu / chữ hoa / Đ) về ký tự ASCII chữ thường không dấu.
// Trả về '\0' nếu là dấu thanh tổ hợp (Combining Mark U+0300..U+036F) cần bỏ qua.
char foldVietnameseCodepoint(int cp);

// Chuẩn hoá chuỗi phục vụ tìm kiếm: bỏ dấu tiếng Việt, chuyển chữ thường, gộp & cắt khoảng trắng thừa.
// Ví dụ: "  BÁNH   Mì Đặc Biệt! " -> "banh mi dac biet!"
String normalizeText(const String& raw);

// Cắt khoảng trắng thừa ở đầu và cuối chuỗi (giữ nguyên dấu tiếng Việt)
String trimWhitespace(const String& raw);

// Kiểm tra văn bản `target` có khớp truy vấn `query` hay không.
// Hỗ trợ: chữ HOA/thường ("BÁNH", "banh"), không dấu ("BANH"), dư khoảng trắng ("  bánh  mì ").
bool matchesQuery(const String& target, const String& query);

// Kiểm tra số điện thoại khách hàng tuỳ chọn:
// Rỗng -> hợp lệ (khách lẻ không cung cấp SĐT). Nếu có nhập -> 9 đến 11 chữ số, bắt đầu bằng '0'.
bool isValidOptionalPhone(const String& phone);

} // namespace SearchUtils
