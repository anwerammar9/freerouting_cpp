#pragma once

#include <optional>
#include <set>
#include <string>
#include <vector>

namespace freerouting::board {
class Pin;
}

namespace freerouting::datastructures {
class IdentifierType;
class IndentFileWriter;
}

namespace freerouting::rules {
class Net;
}

namespace freerouting::designforms::specctra::parser {

class WriteScopeParameter;

/**
 * A net read from the network scope of a dsn file. Port of Java parser.Net.
 */
class Net
{
public:
    /** Writes the (net <name> <subnet> (pins ..)) scope of p_net. Java Net.writeScope. */
    static void write_scope(WriteScopeParameter& p_par, const rules::Net& p_net, const std::vector<board::Pin*>& p_pin_list);
    /** Writes "net <name> <subnet>". Java Net.writeNetId. */
    static void write_net_id(const rules::Net& p_net, datastructures::IndentFileWriter& p_file,
        const datastructures::IdentifierType& p_identifier_type);
    /** Writes "<component>-<pin>". Java Net.writePin. */
    static void write_pin(WriteScopeParameter& p_par, const board::Pin& p_pin);

    /**
     * Net name plus subnet number. Java Net.Id.compareTo orders by name, then subnet number; the
     * defaulted comparison does the same (std::string comparison equals Java's for the ASCII names
     * of the test boards).
     */
    struct Id
    {
        std::string name;
        int subnet_number = 1;

        auto operator<=>(const Id&) const = default;
        bool operator==(const Id&) const = default;
    };

    /** A component pin of a net. Java Net.Pin, ordered by component name, then pin name. */
    struct Pin
    {
        std::string component_name;
        std::string pin_name;

        auto operator<=>(const Pin&) const = default;
        bool operator==(const Pin&) const = default;
    };

    explicit Net(Id p_id) : id(std::move(p_id)) {}

    const Id id;

    /** The pins of this net; nullopt (Java null) until set_pins was called. Java getPins. */
    const std::optional<std::set<Pin>>& get_pins() const { return pin_list_; }

    /** Java setPins: the pins are stored sorted (new TreeSet<>(pinList)). */
    void set_pins(const std::vector<Pin>& p_pins) { pin_list_ = std::set<Pin>(p_pins.begin(), p_pins.end()); }

private:
    std::optional<std::set<Pin>> pin_list_;
};

} // namespace freerouting::designforms::specctra::parser
