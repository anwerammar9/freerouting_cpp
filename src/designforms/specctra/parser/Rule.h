#pragma once

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "datastructures/IdentifierType.h"
#include "datastructures/IndentFileWriter.h"
#include "designforms/specctra/parser/IJFlexScanner.h"

namespace freerouting::rules {
class NetClass;
}

namespace freerouting::designforms::specctra::parser {

class WriteScopeParameter;

/** A rule of a DSN rule scope. Port of Java parser.Rule. */
class Rule
{
public:
    virtual ~Rule() = default;

    /**
     * Reads the rules of a (rule ...) scope up to its closing bracket; the
     * "(rule" was read already. nullopt on error. Java Rule.readScope.
     */
    static std::optional<std::vector<std::shared_ptr<Rule>>> read_scope(IJFlexScanner& p_scanner);

    struct LayerRule
    {
        std::vector<std::string> layer_names;
        std::vector<std::shared_ptr<Rule>> rules;
    };
    /** Reads a (layer_rule <layers> (rule ...)) scope. Java Rule.readLayerRuleScope. */
    static std::optional<LayerRule> read_layer_rule_scope(IJFlexScanner& p_scanner);

    /**
     * Writes the (rule (width ..)) scope of p_net_class, then a (layer_rule ..) for each layer after the first
     * whose trace width differs from layer 0. Java Rule.writeScope.
     */
    static void write_scope(const rules::NetClass& p_net_class, WriteScopeParameter& p_par);

    /**
     * Writes the default rule as a scope: width, default clearance, smd_to_turn_gap and the named clearance
     * classes of p_layer. Java Rule.writeDefaultRule.
     */
    static void write_default_rule(WriteScopeParameter& p_par, int p_layer);

    /** Writes (clearance_class <name>). Java Rule.writeItemClearanceClass. */
    static void write_item_clearance_class(const std::string& p_name, datastructures::IndentFileWriter& p_file,
        const datastructures::IdentifierType& p_identifier_type);

private:
    /** Java Rule.writeLayerRule. */
    static void write_layer_rule(const rules::NetClass& p_net_class, int p_layer_no, WriteScopeParameter& p_par);
    /** Java Rule.writeNonDefaultClearanceRules (no caller in Java 2.1: its call is commented out). */
    static void write_non_default_clearance_rules(WriteScopeParameter& p_par, int p_layer, int p_default_clearance);
    /** Java Rule.writeNamedClearanceRules. */
    static void write_named_clearance_rules(WriteScopeParameter& p_par, int p_layer);
};

/** (width <value>). Java Rule.WidthRule. */
class WidthRule : public Rule
{
public:
    explicit WidthRule(double p_value) : value(p_value) {}
    /** Java Rule.readWidthRule; nullptr if the closing bracket is missing. */
    static std::shared_ptr<WidthRule> read(IJFlexScanner& p_scanner);
    const double value;
};

/** (clearance <value> [(type <class-pairs>)]). Java Rule.ClearanceRule. */
class ClearanceRule : public Rule
{
public:
    ClearanceRule(double p_value, std::vector<std::string> p_class_pairs)
        : value(p_value), clearance_class_pairs(std::move(p_class_pairs)) {}
    /** Java Rule.readClearanceRule. */
    static std::shared_ptr<ClearanceRule> read(IJFlexScanner& p_scanner);
    const double value;
    /** Class pairs like "smd_smd" or "default-wide" (empty: the default clearance). */
    const std::vector<std::string> clearance_class_pairs;
};

} // namespace freerouting::designforms::specctra::parser
