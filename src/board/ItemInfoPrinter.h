#pragma once

// Port of app.freerouting.board.actions.ItemInfoPrinter: the output printer that items, rules and
// library objects print their human-readable information into (Java printInfo). The GUI's info
// window implements it; there is no headless implementation in Java 2.1.

#include <locale>
#include <string>
#include <vector>

namespace freerouting::geometry::planar {
class FloatPoint;
class Shape;
} // namespace freerouting::geometry::planar

namespace freerouting::board {

class Item;

class ItemInfoPrinter
{
public:
    /** Java ItemInfoPrinter.Printable: objects that print information into an ItemInfoPrinter. */
    class Printable
    {
    public:
        virtual ~Printable() = default;
        /** Java printInfo(printer, locale). */
        virtual void print_info(ItemInfoPrinter& p_printer, const std::locale& p_locale) const = 0;
    };

    virtual ~ItemInfoPrinter() = default;

    /** Appends p_string. Returns false if that was not possible. */
    virtual bool append(const std::string& p_string) = 0;
    /** Appends a link that opens a window with the information of p_object. */
    virtual bool append(const std::string& p_link_name, const std::string& p_window_title,
                        const Printable& p_object) = 0;
    /** Appends p_value transformed to the user coordinate system. */
    virtual bool append(double p_value) = 0;
    /** Appends p_point transformed to the user coordinate system. */
    virtual bool append(const geometry::planar::FloatPoint& p_point) = 0;
    /** Appends p_shape transformed to the user coordinate system. */
    virtual bool append(const geometry::planar::Shape& p_shape, const std::locale& p_locale) = 0;
    /** Appends p_value without transforming it to the user coordinate system. */
    virtual bool append_without_transforming(double p_value) = 0;
    /** Appends p_string in bold style. */
    virtual bool append_bold(const std::string& p_string) = 0;
    /** Begins a new line. */
    virtual bool newline() = 0;
    /** Appends a fixed number of spaces. */
    virtual bool indent() = 0;
    /** Appends a link that opens a window with the information of p_items. */
    virtual bool append_items(const std::string& p_link_name, const std::string& p_window_title,
                              const std::vector<const Item*>& p_items) = 0;
    /** Appends a link that opens a window with the information of p_objects. */
    virtual bool append_objects(const std::string& p_button_name, const std::string& p_window_title,
                                const std::vector<const Printable*>& p_objects) = 0;

    /** Java overload resolution: a string literal is append(String), not append(double)/bool. */
    bool append(const char* p_string) { return append(std::string(p_string)); }
};

} // namespace freerouting::board
