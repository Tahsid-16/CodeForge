#ifndef CODEFORGE_COMMON_PRINTF_FORMAT_H
#define CODEFORGE_COMMON_PRINTF_FORMAT_H

#include <cctype>
#include <string>
#include <vector>

namespace codeforge {

// One piece of a printf format string: literal text, or a conversion such as %d / %.2f
struct FormatPiece {
    bool isConversion = false;
    std::string text;      // literal text, or the whole conversion as written ("%5.2f")
    char conversion = 0;   // 'd', 'f' or 's' ('i' is stored as 'd', 'F' as 'f')
    std::string flags;     // any of "-+ 0"
    int width = -1;        // -1 = not given
    int precision = -1;    // -1 = not given
};

// Splits a printf format into pieces. Supported conversions: %d %i (int), %f %lf %F
// (float) and %s (string), with optional flags, width and precision (%-5d, %8.2f).
// "%%" prints a percent sign. Returns false with a message for anything else.
inline bool parsePrintfFormat(const std::string& format, std::vector<FormatPiece>& pieces,
                              std::string& error) {
    pieces.clear();
    std::string literal;
    auto flushLiteral = [&]() {
        if (!literal.empty()) {
            FormatPiece piece;
            piece.text = literal;
            pieces.push_back(piece);
            literal.clear();
        }
    };

    for (size_t i = 0; i < format.size(); ++i) {
        if (format[i] != '%') {
            literal += format[i];
            continue;
        }
        if (i + 1 < format.size() && format[i + 1] == '%') {
            literal += '%';
            ++i;
            continue;
        }

        size_t j = i + 1;
        FormatPiece piece;
        piece.isConversion = true;
        while (j < format.size() && std::string("-+ 0").find(format[j]) != std::string::npos) {
            piece.flags += format[j++];
        }
        if (j < format.size() && std::isdigit(static_cast<unsigned char>(format[j]))) {
            piece.width = 0;
            while (j < format.size() && std::isdigit(static_cast<unsigned char>(format[j]))) {
                piece.width = piece.width * 10 + (format[j++] - '0');
                if (piece.width > 200) {
                    error = "The width in '" + format.substr(i, j - i + 1) + "' is too large.";
                    return false;
                }
            }
        }
        if (j < format.size() && format[j] == '.') {
            ++j;
            piece.precision = 0;
            while (j < format.size() && std::isdigit(static_cast<unsigned char>(format[j]))) {
                piece.precision = piece.precision * 10 + (format[j++] - '0');
                if (piece.precision > 50) {
                    error = "The precision in '" + format.substr(i, j - i + 1) + "' is too large.";
                    return false;
                }
            }
        }
        bool longModifier = false;
        if (j < format.size() && format[j] == 'l') {
            longModifier = true;
            ++j;
        }
        if (j >= format.size()) {
            error = "The format ends with an unfinished '%'; write '%%' to print a percent sign.";
            return false;
        }

        char c = format[j];
        if (std::isalpha(static_cast<unsigned char>(c)) == 0) {
            error = "A '%' must be followed by a conversion such as %d; write '%%' to print a percent sign.";
            return false;
        }
        piece.text = format.substr(i, j - i + 1);
        if (c == 'd' || c == 'i') {
            piece.conversion = 'd';
        } else if (c == 'f' || c == 'F') {
            piece.conversion = 'f';
        } else if (c == 's' && !longModifier) {
            piece.conversion = 's';
        } else if (c == 'c') {
            error = "'" + piece.text + "' is not supported (CodeForge has no char type); use %d, %f or %s.";
            return false;
        } else {
            error = "'" + piece.text + "' is not supported; use %d (int), %f (float) or %s (string).";
            return false;
        }

        flushLiteral();
        pieces.push_back(piece);
        i = j;
    }
    flushLiteral();
    return true;
}

} // namespace codeforge

#endif // CODEFORGE_COMMON_PRINTF_FORMAT_H
