#include "designforms/specctra/parser/Rule.h"

#include "board/BasicBoard.h"
#include "board/Layer.h"
#include "datastructures/JavaFormat.h"
#include "designforms/specctra/parser/DsnFile.h"
#include "designforms/specctra/parser/Keyword.h"
#include "designforms/specctra/parser/ScopeKeyword.h"
#include "designforms/specctra/parser/SpecctraDsnStreamReader.h"
#include "designforms/specctra/parser/WriteScopeParameter.h"
#include "logger/FRLogger.h"
#include "rules/BoardRules.h"
#include "rules/ClearanceMatrix.h"
#include "rules/NetClass.h"

namespace freerouting::designforms::specctra::parser {

namespace {
void warn(const std::string& p_message) { logger::FRLogger::instance().warn(p_message); }

double next_double_or_zero(IJFlexScanner& p_scanner, const char* p_where)
{
    const std::optional<double> value = p_scanner.next_double();
    if (!value)
    {
        // Java unboxes a null Double here (NullPointerException).
        warn(std::string(p_where) + ": number expected at '" + p_scanner.get_scope_identifier() + "'");
        return 0;
    }
    return *value;
}
} // namespace

std::optional<std::vector<std::shared_ptr<Rule>>> Rule::read_scope(IJFlexScanner& p_scanner)
{
    std::vector<std::shared_ptr<Rule>> result;
    Token curr_token;
    for (;;)
    {
        const Token prev_token = curr_token;
        curr_token = p_scanner.next_token();
        if (curr_token.is_eof())
        {
            warn("Rule.read_scope: unexpected end of file at '" + p_scanner.get_scope_identifier() + "'");
            return std::nullopt;
        }
        if (curr_token.is(Keyword::CLOSED_BRACKET))
        {
            // end of scope
            break;
        }
        if (prev_token.is(Keyword::OPEN_BRACKET))
        {
            // every rule starts with a "("
            std::shared_ptr<Rule> curr_rule;
            if (curr_token.is(Keyword::WIDTH))
            {
                curr_rule = WidthRule::read(p_scanner);
            }
            else if (curr_token.is(Keyword::CLEARANCE))
            {
                curr_rule = ClearanceRule::read(p_scanner);
            }
            else
            {
                ScopeKeyword::skip_scope(p_scanner);
            }
            if (curr_rule != nullptr)
            {
                result.push_back(std::move(curr_rule));
            }
        }
    }
    return result;
}

std::optional<Rule::LayerRule> Rule::read_layer_rule_scope(IJFlexScanner& p_scanner)
{
    LayerRule result;
    for (;;)
    {
        p_scanner.yybegin(SpecctraDsnStreamReader::LAYER_NAME);
        const Token next_token = p_scanner.next_token();
        if (next_token.is(Keyword::OPEN_BRACKET))
        {
            break;
        }
        if (!next_token.is_string())
        {
            warn("Rule.read_layer_rule_scope: string expected at '" + p_scanner.get_scope_identifier() + "'");
            return std::nullopt;
        }
        result.layer_names.push_back(next_token.string_value);
    }
    for (;;)
    {
        const Token next_token = p_scanner.next_token();
        if (next_token.is(Keyword::CLOSED_BRACKET))
        {
            break;
        }
        if (!next_token.is(Keyword::RULE))
        {
            warn("Rule.read_layer_rule_scope: rule expected at '" + p_scanner.get_scope_identifier() + "'");
            return std::nullopt;
        }
        // Java ruleList.addAll(readScope(scanner)) throws on a null result.
        std::optional<std::vector<std::shared_ptr<Rule>>> rules = read_scope(p_scanner);
        if (!rules)
        {
            return std::nullopt;
        }
        result.rules.insert(result.rules.end(), rules->begin(), rules->end());
    }
    return result;
}

std::shared_ptr<WidthRule> WidthRule::read(IJFlexScanner& p_scanner)
{
    const double value = next_double_or_zero(p_scanner, "Rule.read_width_rule");
    if (!p_scanner.next_closing_bracket())
    {
        return nullptr;
    }
    return std::make_shared<WidthRule>(value);
}

std::shared_ptr<ClearanceRule> ClearanceRule::read(IJFlexScanner& p_scanner)
{
    const double value = next_double_or_zero(p_scanner, "Rule.read_clearance_rule");
    std::vector<std::string> class_pairs;
    Token next_token = p_scanner.next_token();
    if (!next_token.is(Keyword::CLOSED_BRACKET))
    {
        // look for "(type"
        if (!next_token.is(Keyword::OPEN_BRACKET))
        {
            warn("Rule.read_clearance_rule: ( expected at '" + p_scanner.get_scope_identifier() + "'");
            return nullptr;
        }
        next_token = p_scanner.next_token();
        if (!next_token.is(Keyword::TYPE))
        {
            warn("Rule.read_clearance_rule: type expected at '" + p_scanner.get_scope_identifier() + "'");
            return nullptr;
        }
        class_pairs = p_scanner.next_string_list(DsnFile::kClassClearanceSeparator);
        // check the closing ")" of "(type" and of "(clear"
        if (!p_scanner.next_closing_bracket() || !p_scanner.next_closing_bracket())
        {
            warn("Rule.read_clearance_rule: closing bracket expected at '" + p_scanner.get_scope_identifier() + "'");
            return nullptr;
        }
    }
    return std::make_shared<ClearanceRule>(value, std::move(class_pairs));
}


// ---- write part (T204b) -------------------------------------------------------------------------------------

void Rule::write_scope(const rules::NetClass& p_net_class, WriteScopeParameter& p_par)
{
    p_par.file.start_scope();
    p_par.file << "rule";

    // write the trace width
    const int default_trace_half_width = p_net_class.get_trace_half_width(0);
    const double trace_width = 2 * p_par.coordinate_transform.board_to_dsn(default_trace_half_width);
    p_par.file.new_line();
    p_par.file << "(width ";
    p_par.file << datastructures::java_double_to_string(trace_width);
    p_par.file << ")";
    p_par.file.end_scope();
    const int layer_count = p_par.board->get_layer_structure().layer_count();
    for (int i = 1; i < layer_count; ++i)
    {
        if (p_net_class.get_trace_half_width(i) != default_trace_half_width)
        {
            write_layer_rule(p_net_class, i, p_par);
        }
    }
}

void Rule::write_layer_rule(const rules::NetClass& p_net_class, int p_layer_no, WriteScopeParameter& p_par)
{
    p_par.file.start_scope();
    p_par.file << "layer_rule ";

    const auto& curr_board_layer = p_par.board->get_layer_structure().get_layer(p_layer_no);

    p_par.file << curr_board_layer->name;
    p_par.file.start_scope();
    p_par.file << "rule ";

    const int curr_trace_half_width = p_net_class.get_trace_half_width(p_layer_no);

    // write the trace width
    const double trace_width = 2 * p_par.coordinate_transform.board_to_dsn(curr_trace_half_width);
    p_par.file.new_line();
    p_par.file << "(width ";
    p_par.file << datastructures::java_double_to_string(trace_width);
    p_par.file << ") ";
    p_par.file.end_scope();
    p_par.file.end_scope();
}

void Rule::write_default_rule(WriteScopeParameter& p_par, int p_layer)
{
    const rules::BoardRules& board_rules = p_par.board->get_rules();
    p_par.file.start_scope();
    p_par.file << "rule";
    // write the trace width
    const double trace_width =
        2 * p_par.coordinate_transform.board_to_dsn(board_rules.get_default_net_class()->get_trace_half_width(0));
    p_par.file.new_line();
    p_par.file << "(width ";
    p_par.file << datastructures::java_double_to_string(trace_width);
    p_par.file << ")";
    // write the default clearance rule
    const int default_cl_no = rules::BoardRules::default_clearance_class();
    const int default_board_clearance =
        board_rules.get_clearance_matrix().get_value(default_cl_no, default_cl_no, p_layer, false);
    const double default_clearance = p_par.coordinate_transform.board_to_dsn(default_board_clearance);
    p_par.file.new_line();
    // write the default clearance
    p_par.file << "(clearance ";
    p_par.file << datastructures::java_double_to_string(default_clearance);
    p_par.file << ")";
    // write the smd_to_turn_gap
    const double smd_to_turn_dist = p_par.coordinate_transform.board_to_dsn(board_rules.get_pin_edge_to_turn_dist());
    p_par.file.new_line();
    p_par.file << "(clearance ";
    p_par.file << datastructures::java_double_to_string(smd_to_turn_dist);
    p_par.file << " (type smd_to_turn_gap))";

    // write the named clearance rules from the clearance matrix
    write_named_clearance_rules(p_par, p_layer);
    // write_non_default_clearance_rules(p_par, p_layer, default_board_clearance);  (commented out in Java)

    p_par.file.end_scope();
}

void Rule::write_non_default_clearance_rules(WriteScopeParameter& p_par, int p_layer, int p_default_clearance)
{
    const rules::ClearanceMatrix& cl_matrix = p_par.board->get_rules().get_clearance_matrix();
    const int cl_count = cl_matrix.get_class_count();

    for (int i = 1; i <= cl_count; ++i)
    {
        for (int j = i; j < cl_count; ++j)
        {
            const int curr_board_clearance = cl_matrix.get_value(i, j, p_layer, false);

            if (curr_board_clearance == p_default_clearance)
            {
                continue;
            }

            const double curr_clearance = p_par.coordinate_transform.board_to_dsn(curr_board_clearance);
            p_par.file.new_line();
            p_par.file << "(clearance ";
            p_par.file << datastructures::java_double_to_string(curr_clearance);
            p_par.file << " (type ";
            p_par.identifier_type.write(cl_matrix.get_name(i), p_par.file.stream());
            p_par.file << DsnFile::kClassClearanceSeparator;
            p_par.identifier_type.write(cl_matrix.get_name(j), p_par.file.stream());
            p_par.file << "))";
        }
    }
}

void Rule::write_named_clearance_rules(WriteScopeParameter& p_par, int p_layer)
{
    const rules::ClearanceMatrix& cl_matrix = p_par.board->get_rules().get_clearance_matrix();
    const int cl_count = cl_matrix.get_class_count();

    for (int i = 1; i < cl_count; ++i)
    {
        if (cl_matrix.get_name(i) == "default")
        {
            continue;
        }

        const int curr_board_clearance = cl_matrix.get_value(i, i, p_layer, false);
        const double curr_clearance = p_par.coordinate_transform.board_to_dsn(curr_board_clearance);

        p_par.file.new_line();
        p_par.file << "(clearance ";
        p_par.file << datastructures::java_double_to_string(curr_clearance);
        p_par.file << " (type ";
        p_par.identifier_type.write(cl_matrix.get_name(i), p_par.file.stream());
        p_par.file << "))";
    }
}

void Rule::write_item_clearance_class(const std::string& p_name, datastructures::IndentFileWriter& p_file,
    const datastructures::IdentifierType& p_identifier_type)
{
    p_file.new_line();
    p_file << "(clearance_class ";
    p_identifier_type.write(p_name, p_file.stream());
    p_file << ")";
}

} // namespace freerouting::designforms::specctra::parser
