#include "board/ItemInfoPrinter.h"

#include "datastructures/JavaFormat.h"
#include "geometry/planar/Point.h"
#include "geometry/planar/Shape.h"

#include <gtest/gtest.h>

namespace freerouting::board {
namespace {

/** A text printer: Java 2.1 has only the GUI implementation, this one records what is printed. */
class TextItemInfoPrinter final : public ItemInfoPrinter
{
public:
    using ItemInfoPrinter::append;

    bool append(const std::string& p_string) override
    {
        text += p_string;
        return true;
    }
    bool append(const std::string& p_link_name, const std::string& p_window_title, const Printable&) override
    {
        text += "[" + p_link_name + "|" + p_window_title + "]";
        return true;
    }
    bool append(double p_value) override { return append(datastructures::java_number_format(p_value / 10, 0, 4)); }
    bool append(const geometry::planar::FloatPoint& p_point) override { return append(p_point.to_string()); }
    bool append(const geometry::planar::Shape& p_shape, const std::locale&) override
    {
        return append(p_shape.to_string());
    }
    bool append_without_transforming(double p_value) override
    {
        return append(datastructures::java_number_format(p_value, 0, 4));
    }
    bool append_bold(const std::string& p_string) override { return append("*" + p_string + "*"); }
    bool newline() override { return append("\n"); }
    bool indent() override { return append("   "); }
    bool append_items(const std::string& p_link_name, const std::string&, const std::vector<const Item*>& p_items) override
    {
        return append(p_link_name + "(" + std::to_string(p_items.size()) + ")");
    }
    bool append_objects(const std::string& p_button_name, const std::string&,
                        const std::vector<const Printable*>& p_objects) override
    {
        return append(p_button_name + "(" + std::to_string(p_objects.size()) + ")");
    }

    std::string text;
};

class NamedPrintable final : public ItemInfoPrinter::Printable
{
public:
    void print_info(ItemInfoPrinter& p_printer, const std::locale&) const override
    {
        p_printer.append_bold("padstack");
        p_printer.append(" ");
        p_printer.append(25.0);
        p_printer.append(", ");
        p_printer.append_without_transforming(25.0);
        p_printer.newline();
    }
};

TEST(ItemInfoPrinterTest, PrintableWritesThroughTheInterface)
{
    TextItemInfoPrinter printer;
    NamedPrintable printable;
    printable.print_info(printer, std::locale::classic());
    printer.append("via", "Via info", printable);
    printer.append_objects("rules", "Rules", {&printable, &printable});
    EXPECT_EQ(printer.text, "*padstack* 2.5, 25\n[via|Via info]rules(2)");
}

} // namespace
} // namespace freerouting::board
