// SPDX-License-Identifier: MIT
// Copyright (c) 2026 MINRES Technologies GmbH

#include "context_parser.h"
#include "vhdlParser/vhdlParser.h"
#include <algorithm>
#include <ast_node_factory.h>
#include <ast_nodes.h>
#include <cctype>
#include <sstream>
#include <stdexcept>

namespace parser {
namespace context {
using namespace vhdl_antlr;

static std::vector<ast::interface_declaration_item> parse_function_parameter(vhdlParser::Interface_elementContext*, ast::ast_node_factory&);

static std::vector<ast::interface_declaration_item> parse_generic_element(vhdlParser::Interface_elementContext*, ast::ast_node_factory&);

namespace {
std::string get_identifier(vhdlParser::IdentifierContext* ctx) {
    if(ctx->BASIC_IDENTIFIER())
        return ctx->BASIC_IDENTIFIER()->getText();
    if(ctx->EXTENDED_IDENTIFIER())
        return ctx->EXTENDED_IDENTIFIER()->getText();
    throw std::runtime_error("Unsupported identifier");
}

std::string get_literal(vhdlParser::Name_literalContext* ctx) {
    if(auto i = ctx->identifier())
        return get_identifier(i);
    if(auto o = ctx->operator_symbol())
        return o->STRING_LITERAL()->getText();
    if(auto c = ctx->CHARACTER_LITERAL())
        return c->getText();
    throw std::runtime_error("Unsupported literal");
}

std::string get_optional_name(vhdlParser::NameContext* ctx) { return ctx->getText(); }

std::string parse_actual_designator(vhdlParser::Actual_designatorContext* ctx) { return ctx->getText(); }

std::string parse_actual_part(vhdlParser::Actual_partContext* ctx) {
    if(auto name = ctx->name()) {
        auto actual_designator = parse_actual_designator(ctx->actual_designator());
        if(actual_designator.empty())
            return get_optional_name(name);
        auto name_text = get_optional_name(name);
        std::string actual;
        actual.reserve(name_text.size() + actual_designator.size() + 2);
        actual += name_text;
        actual.push_back('(');
        actual += actual_designator;
        actual.push_back(')');
        return actual;
    }
    return parse_actual_designator(ctx->actual_designator());
}

std::string find_label_between(const std::vector<vhdlParser::LabelContext*>& labels, long long after_token, long long before_token) {
    for(auto label : labels) {
        auto start = label->getStart()->getTokenIndex();
        auto stop = label->getStop()->getTokenIndex();
        if(start > after_token && stop < before_token)
            return get_identifier(label->identifier());
    }
    return "";
}

std::string find_label_after(const std::vector<vhdlParser::LabelContext*>& labels, long long after_token) {
    for(auto label : labels) {
        if(label->getStart()->getTokenIndex() > after_token)
            return get_identifier(label->identifier());
    }
    return "";
}

std::string get_designator(vhdlParser::DesignatorContext* ctx) {
    if(!ctx)
        return "";
    if(auto id = ctx->identifier())
        return get_identifier(id);
    if(auto op = ctx->operator_symbol())
        return op->getText();
    return "";
}

bool is_valid_resolution_indication(vhdlParser::Resolution_indicationContext* ctx) {
    if(!ctx)
        return false;
    if(ctx->name())
        return true;
    auto element = ctx->element_resolution();
    if(!element)
        return false;
    if(auto array = element->array_element_resolution())
        return is_valid_resolution_indication(array->resolution_indication());
    if(auto record = element->record_resolution()) {
        for(auto entry : record->record_element_resolution()) {
            if(!is_valid_resolution_indication(entry->resolution_indication()))
                return false;
        }
        return true;
    }
    return false;
}

void get_text(antlr4::RuleContext* ctx, std::stringstream& ss) {
    if(ctx->children.empty()) {
        return;
    }

    for(size_t i = 0; i < ctx->children.size(); i++) {
        antlr4::tree::ParseTree* tree = ctx->children[i];
        if(auto rule_context = dynamic_cast<antlr4::RuleContext*>(tree))
            get_text(rule_context, ss);
        else {
            if(ss.str().size())
                ss << " ";
            ss << tree->getText();
        }
    }
}

std::string get_text(antlr4::ParserRuleContext* ctx) {
    if(ctx->children.empty()) {
        return "";
    }
    std::stringstream ss;
    get_text(ctx, ss);
    return ss.str();
}
} // namespace

ast::name_node* parse(vhdlParser::Entity_tagContext* ctx, ast::ast_node_factory& anf) {
    // entity_tag:
    //     identifier
    //     | CHARACTER_LITERAL
    //     | operator_symbol
    // ;
    if(!ctx)
        return nullptr;
    auto node = anf.create<ast::name_node>(ctx);
    if(auto id = ctx->identifier())
        node->value = get_identifier(id);
    else if(auto op = ctx->operator_symbol())
        node->value = op->getText();
    else if(auto ch = ctx->CHARACTER_LITERAL())
        node->value = ch->getText();
    return node;
}

void parse(vhdlParser::SignatureContext* ctx, std::vector<ast::type_mark*>& type_marks, ast::type_mark*& return_type_mark,
           ast::ast_node_factory& anf) {
    // signature:
    //     LSQUARE_BR ( type_mark ( COMMA type_mark )* )? ( KW_RETURN type_mark )? RSQUARE_BR
    // ;
    if(!ctx)
        return;
    return_type_mark = nullptr;
    const auto& parsed_type_marks = ctx->type_mark();
    const auto type_count = parsed_type_marks.size();
    const auto has_return = ctx->KW_RETURN() != nullptr;
    const auto parameter_count = has_return && type_count > 0 ? type_count - 1 : type_count;
    type_marks.reserve(parameter_count);
    for(size_t i = 0; i < parameter_count; ++i)
        type_marks.emplace_back(parse(parsed_type_marks[i], anf));
    if(has_return && type_count > 0)
        return_type_mark = parse(parsed_type_marks.back(), anf);
}

ast::name_node* parse(vhdlParser::NameContext* ctx, ast::ast_node_factory& anf) {
    // name:
    //     name_literal
    //       | name (
    //             name_slice_part // name_index was removed as it is same as call
    //             | name_attribute_part
    //             | association_list // call args
    //             | DOT suffix
    //         )
    //       | external_name
    // ;
    if(!ctx)
        return nullptr;

    auto node = anf.create<ast::name_node>(ctx);

    if(auto literal = ctx->name_literal()) {
        node->value = get_literal(literal);
        return node;
    }

    if(auto external = ctx->external_name()) {
        node->kind = ast::name_kind_e::EXTERNAL;
        node->value = get_text(external);
        auto info = anf.create<ast::external_name_info>(external);
        info->object_class = external->KW_CONSTANT()   ? ast::entity_class_e::CONSTANT
                             : external->KW_VARIABLE() ? ast::entity_class_e::VARIABLE
                                                       : ast::entity_class_e::SIGNAL;
        info->subtype = parse(external->subtype_indication(), anf);
        auto path = external->external_pathname();
        if(auto package = path->package_pathname()) {
            info->path_kind = ast::external_path_kind_e::PACKAGE;
            for(auto* id : package->identifier())
                info->path.push_back({get_identifier(id), {}});
        } else {
            vhdlParser::Partial_pathnameContext* partial;
            if(auto absolute = path->absolute_pathname()) {
                info->path_kind = ast::external_path_kind_e::ABSOLUTE;
                partial = absolute->partial_pathname();
            } else {
                auto relative = path->relative_pathname();
                info->upward_levels = relative->UP().size();
                partial = relative->partial_pathname();
            }
            for(auto* part : partial->pathname_element()) {
                ast::external_path_element element{};
                element.identifier = get_identifier(part->label()->identifier());
                if(part->expression())
                    element.index = parse(part->expression(), anf);
                info->path.push_back(element);
            }
            info->path.push_back({get_identifier(partial->identifier()), {}});
        }
        node->external = info;
        return node;
    }

    node->prefix = parse(ctx->name(), anf);

    if(auto slice = ctx->name_slice_part()) {
        node->kind = ast::name_kind_e::SLICE;
        auto part = anf.create<ast::name_slice>(slice);
        part->range = parse(slice->explicit_range(), anf);
        node->slice = part;
        return node;
    }

    if(auto attribute = ctx->name_attribute_part()) {
        node->kind = ast::name_kind_e::ATTRIBUTE;
        auto part = anf.create<ast::name_attribute>(attribute);
        if(auto signature = attribute->signature()) {
            part->signatue = anf.create<ast::signature>(signature);
            parse(signature, part->signatue->type_marks, part->signatue->return_type_mark, anf);
        }
        part->designator = attribute->attribute_designator()->getText();
        if(attribute->expression())
            part->argument = parse(attribute->expression(), anf);
        node->value = part->designator;
        node->attribute = part;
        return node;
    }

    if(auto associations = ctx->association_list()) {
        node->kind = ast::name_kind_e::CALL;
        auto part = anf.create<ast::name_arguments>(associations);
        part->associations = parse(associations, anf);
        node->arguments = part;
        return node;
    }

    if(auto suffix = ctx->suffix()) {
        node->kind = ast::name_kind_e::SELECTED;
        node->value = suffix->KW_ALL() ? suffix->getText() : get_literal(suffix->name_literal());
    }

    return node;
}

ast::type_mark* parse(vhdlParser::Type_markContext* ctx, ast::ast_node_factory& anf) {
    if(!ctx)
        return nullptr;
    auto node = anf.create<ast::type_mark>(ctx);
    if(auto selected = ctx->selected_name()) {
        node->name = anf.create<ast::name_node>(selected->identifier());
        node->name->value = get_identifier(selected->identifier());
        for(auto* suffix : selected->suffix()) {
            auto part = anf.create<ast::name_node>(suffix);
            part->kind = ast::name_kind_e::SELECTED;
            part->prefix = node->name;
            part->value = suffix->KW_ALL() ? "all" : get_literal(suffix->name_literal());
            node->name = part;
        }
    } else {
        auto attribute = ctx->attribute_name();
        auto part = attribute->name_attribute_part();
        node->name = anf.create<ast::name_node>(attribute);
        node->name->kind = ast::name_kind_e::ATTRIBUTE;
        node->name->prefix = parse(attribute->name(), anf);
        node->name->attribute = anf.create<ast::name_attribute>(part);
        node->name->attribute->designator = part->attribute_designator()->getText();
        node->name->value = node->name->attribute->designator;
        if(part->signature()) {
            node->name->attribute->signatue = anf.create<ast::signature>(part->signature());
            auto sig = node->name->attribute->signatue;
            parse(part->signature(), sig->type_marks, sig->return_type_mark, anf);
        }
        if(part->expression())
            node->name->attribute->argument = parse(part->expression(), anf);
    }
    return node;
}

ast::explicit_range* parse(vhdlParser::Explicit_rangeContext* ctx, ast::ast_node_factory& anf) {
    // explicit_range:
    //       simple_expression direction simple_expression
    // ;
    auto node = anf.create<ast::explicit_range>(ctx);
    node->left = parse(ctx->simple_expression(0), anf);
    node->right = parse(ctx->simple_expression(1), anf);
    node->direction = ctx->direction()->KW_DOWNTO() ? ast::direction_e::DOWNTO : ast::direction_e::TO;
    return node;
}

ast::attribute_range* parse(vhdlParser::Attribute_nameContext* ctx, ast::ast_node_factory& anf) {
    // attribute_name:
    //     name name_attribute_part
    // ;
    auto node = anf.create<ast::attribute_range>(ctx);
    node->name = ctx->name()->getText();
    node->attribute_designator = ctx->name_attribute_part()->attribute_designator()->getText();
    if(ctx->name_attribute_part()->expression())
        node->argument = parse(ctx->name_attribute_part()->expression(), anf);
    return node;
}

ast::subtype_indication* parse(vhdlParser::Subtype_indicationContext* ctx, ast::ast_node_factory& anf) {
    // subtype_indication:
    //       ( resolution_indication )? type_mark ( constraint )?
    // ;
    auto node = anf.create<ast::subtype_indication>(ctx);
    if(auto resolution = ctx->resolution_indication())
        node->resolution = parse(resolution, anf);
    node->type = parse(ctx->type_mark(), anf);
    if(auto constraint = ctx->constraint())
        node->constr = parse(constraint, anf);
    return node;
}

ast::physical_unit_definition* parse(vhdlParser::Physical_type_definitionContext* ctx, ast::ast_node_factory& anf) {
    // physical_type_definition:
    //       range_constraint
    //           KW_UNITS
    //               primary_unit_declaration
    //               ( secondary_unit_declaration )*
    //           KW_END KW_UNITS ( identifier )?
    // ;
    auto node = anf.create<ast::physical_unit_definition>(ctx);
    node->primary_unit = get_identifier(ctx->primary_unit_declaration()->identifier());

    const auto& secondary_units = ctx->secondary_unit_declaration();
    for(auto secondary : secondary_units) {
        auto snode = anf.create<ast::secondary_unit>(secondary);
        snode->identifier = get_identifier(secondary->identifier());
        auto literal = secondary->physical_literal();
        if(literal->DECIMAL_LITERAL())
            snode->magnitude = literal->DECIMAL_LITERAL()->getText();
        else if(literal->BASED_LITERAL())
            snode->magnitude = literal->BASED_LITERAL()->getText();
        if(literal->DECIMAL_LITERAL())
            snode->physical_literal_type = ast::physical_unit_lieral_e::DECIMAL;
        else if(literal->BASED_LITERAL())
            snode->physical_literal_type = ast::physical_unit_lieral_e::BASED;
        snode->physical_literal_name = parse(literal->name(), anf);
        node->secondary_unit_identifiers.push_back(snode);
    }
    return node;
}

ast::type_definition_item parse(vhdlParser::Type_definitionContext* ctx, ast::ast_node_factory& anf) {
    // type_definition:
    //       scalar_type_definition
    //       | composite_type_definition
    //       | access_type_definition
    //       | file_type_definition
    //       | protected_type_definition
    // ;
    if(auto scalar = ctx->scalar_type_definition()) {
        if(auto enumeration = scalar->enumeration_type_definition()) {
            auto node = anf.create<ast::enumeration_type_definition>(scalar);
            const auto& literals = enumeration->enumeration_literal();
            node->enumeration_literals.reserve(literals.size());
            for(auto literal : literals) {
                if(auto identifier = literal->identifier()) {
                    auto lit = anf.create<ast::enumeration_literal>(scalar);
                    lit->literal = get_identifier(identifier);
                    lit->type = node;
                    node->enumeration_literals.emplace_back(lit);
                } else if(auto character = literal->CHARACTER_LITERAL()) {
                    auto lit = anf.create<ast::enumeration_literal>(scalar);
                    lit->literal = character->getText();
                    lit->type = node;
                    node->enumeration_literals.emplace_back(lit);
                }
            }
            return node;
        }

        auto node = anf.create<ast::numeric_type_definition>(scalar);
        vhdlParser::RangeContext* range = nullptr;
        if(auto integer = scalar->integer_type_definition())
            range = integer->range_constraint()->range();
        else if(auto floating = scalar->floating_type_definition())
            range = floating->range_constraint()->range();
        else if(auto physical = scalar->physical_type_definition()) {
            range = physical->range_constraint()->range();
            node->physical_unit = parse(physical, anf);
        }
        if(range) {
            if(range->explicit_range())
                node->range = parse(range->explicit_range(), anf);
            else if(range->attribute_name())
                node->range = parse(range->attribute_name(), anf);
        }
        return node;
    }

    if(auto composite = ctx->composite_type_definition()) {
        if(auto atd = composite->array_type_definition()) {
            if(auto unbounded = atd->unbounded_array_definition()) {
                auto node = anf.create<ast::unbounded_array_definition>(unbounded);
                const auto& definitions = unbounded->index_subtype_definition();
                node->index_subtype_definitions.reserve(definitions.size());
                for(auto definition : definitions)
                    node->index_subtype_definitions.emplace_back(parse(definition->type_mark(), anf));
                node->subtype_indication_ = parse(unbounded->subtype_indication(), anf);
                return node;
            } else if(auto constrained = atd->constrained_array_definition()) {
                auto node = anf.create<ast::constrained_array_definition>(constrained);
                const auto& ranges = constrained->index_constraint()->discrete_range();
                node->index_constraints.reserve(ranges.size());
                for(auto range : ranges)
                    node->index_constraints.emplace_back(parse(range, anf));
                node->subtype_indication_ = parse(constrained->subtype_indication(), anf);
                return node;
            }
        } else if(auto record = composite->record_type_definition()) {
            auto node = anf.create<ast::record_type_definition>(record);
            const auto& declarations = record->element_declaration();
            node->element_declarations.reserve(declarations.size());
            for(auto declaration : declarations) {
                for(auto identifier : declaration->identifier_list()->identifier()) {
                    auto element = anf.create<ast::element_declaration>(identifier);
                    element->identifier = get_identifier(identifier);
                    element->element_subtype_definition = parse(declaration->element_subtype_definition()->subtype_indication(), anf);
                    node->element_declarations.emplace_back(element);
                }
            }
            if(auto identifier = record->identifier())
                node->identifier = get_identifier(identifier);
            return node;
        }
    }

    if(auto access = ctx->access_type_definition())
        return parse(access->subtype_indication(), anf);

    if(auto file = ctx->file_type_definition()) {
        return parse(file->type_mark(), anf);
    }

    if(auto protected_type = ctx->protected_type_definition()) {
        auto node = anf.create<ast::protected_type_definition>(protected_type);
        if(auto declaration = protected_type->protected_type_declaration()) {
            node->type = ast::protected_type_e::DECL;
            for(auto item : declaration->protected_type_declarative_item()) {
                if(auto subprogram = item->subprogram_declaration())
                    node->declarations.emplace_back(parse(subprogram, anf));
                else if(auto instantiation = item->subprogram_instantiation_declaration())
                    node->declarations.emplace_back(parse(instantiation, anf));
                else if(auto attribute = item->attribute_specification())
                    node->declarations.emplace_back(parse(attribute, anf));
                else if(auto use_clause = item->use_clause())
                    node->declarations.emplace_back(parse(use_clause, anf));
            }
        } else if(auto body = protected_type->protected_type_body()) {
            node->type = ast::protected_type_e::BODY;
            for(auto item : body->process_declarative_item()) {
                for(auto& parsed : parse(item, anf))
                    std::visit([node](auto value) { node->body_declarations.emplace_back(value); }, parsed);
            }
        }
        return node;
    }

    throw std::runtime_error("Unsupported type_definition");
}

ast::discrete_range_item parse(vhdlParser::Discrete_rangeContext* ctx, ast::ast_node_factory& anf) {
    if(auto subtype = ctx->discrete_subtype_indication()) {
        auto node = anf.create<ast::subtype_indication>(subtype);
        node->type = parse(subtype->type_mark(), anf);
        if(auto range = subtype->range()) {
            if(range->explicit_range())
                node->constr = parse(range->explicit_range(), anf);
            else
                node->constr = parse(range->attribute_name(), anf);
        }
        return node;
    }
    auto range = ctx->range();
    if(auto attribute = range->attribute_name())
        return parse(attribute, anf);
    if(auto explicit_range = range->explicit_range())
        return parse(explicit_range, anf);
    throw std::runtime_error("Unsupported discrete_range");
}

ast::array_constraint* parse(vhdlParser::Array_constraintContext* ctx, ast::ast_node_factory& anf) {
    // array_constraint:
    //       index_constraint ( array_element_constraint )?
    //       | LPAREN KW_OPEN RPAREN ( array_element_constraint )?
    // ;
    auto node = anf.create<ast::array_constraint>(ctx);
    node->is_open = ctx->KW_OPEN();
    if(ctx->array_element_constraint())
        node->element_constraint = parse(ctx->array_element_constraint()->element_constraint(), anf);
    if(auto index = ctx->index_constraint()) {
        const auto& ranges = index->discrete_range();
        node->index_constraint.reserve(ranges.size());
        for(auto range : ranges)
            node->index_constraint.emplace_back(parse(range, anf));
    }
    return node;
}

ast::constraint_item parse(vhdlParser::Element_constraintContext* ctx, ast::ast_node_factory& anf) {
    // element_constraint:
    //       array_constraint
    //       | record_constraint
    // ;
    if(auto array = ctx->array_constraint())
        return parse(array, anf);
    if(auto record = ctx->record_constraint())
        return parse(record, anf);

    throw std::runtime_error("Unsupported element_constraint");
}

ast::record_constraint* parse(vhdlParser::Record_constraintContext* ctx, ast::ast_node_factory& anf) {
    // record_constraint:
    //       LPAREN record_element_constraint ( COMMA record_element_constraint )* RPAREN
    // ;
    auto node = anf.create<ast::record_constraint>(ctx);
    const auto& constraints = ctx->record_element_constraint();
    node->constraint.reserve(constraints.size());
    for(auto element : constraints) {
        ast::record_element_constraint item{};
        item.identifier = get_identifier(element->identifier());
        if(auto nested = element->element_constraint()) {
            auto indication = anf.create<ast::subtype_indication>(nested);
            indication->constr = parse(nested, anf);
            item.indication = indication;
        }
        node->constraint.emplace_back(item);
    }
    return node;
}

ast::resolution_item parse(vhdlParser::Element_resolutionContext* ctx, ast::ast_node_factory& anf) {
    // element_resolution: array_element_resolution | record_resolution;
    if(auto array = ctx->array_element_resolution())
        return parse(array->resolution_indication(), anf);

    if(auto record = ctx->record_resolution()) {
        auto node = anf.create<ast::record_resolution>(record);
        const auto& elements = record->record_element_resolution();
        node->elems.reserve(elements.size());
        for(auto element : elements) {
            auto item = anf.create<ast::record_element_resolution>(element);
            item->identifier = get_identifier(element->identifier());
            item->resolution = parse(element->resolution_indication(), anf);
            node->elems.emplace_back(item);
        }
        return node;
    }

    throw std::runtime_error("Unsupported element_resolution");
}

ast::resolution_indication* parse(vhdlParser::Resolution_indicationContext* ctx, ast::ast_node_factory& anf) {
    // resolution_indication:
    //       name
    //       | LPAREN element_resolution RPAREN
    // ;
    if(!is_valid_resolution_indication(ctx))
        throw std::runtime_error("Unsupported resolution_indication");

    auto node = anf.create<ast::resolution_indication>(ctx);
    if(auto name = ctx->name())
        node->name = name->getText();
    else
        node->elem_resolution = parse(ctx->element_resolution(), anf);
    return node;
}

ast::component_specification* parse(vhdlParser::Component_specificationContext* ctx, ast::ast_node_factory& anf) {
    // component_specification:
    //       instantiation_list COLON name
    // ;
    auto node = anf.create<ast::component_specification>(ctx);
    auto instantiation_list = ctx->instantiation_list();
    if(instantiation_list->KW_OTHERS()) {
        node->instantiations.emplace_back(instantiation_list->KW_OTHERS()->getText());
    } else if(instantiation_list->KW_ALL()) {
        node->instantiations.emplace_back(instantiation_list->KW_ALL()->getText());
    } else {
        const auto& labels = instantiation_list->label();
        node->instantiations.reserve(labels.size());
        for(auto label : labels)
            node->instantiations.emplace_back(get_identifier(label->identifier()));
    }
    node->name = ctx->name()->getText();
    return node;
}

ast::binding_indication* parse(vhdlParser::Binding_indicationContext* ctx, ast::ast_node_factory& anf) {
    // binding_indication:
    //       ( KW_USE entity_aspect )?
    //       ( generic_map_aspect )?
    //       ( port_map_aspect )?
    // ;
    auto node = anf.create<ast::binding_indication>(ctx);
    if(auto entity_aspect = ctx->entity_aspect()) {
        if(entity_aspect->KW_OPEN()) {
            node->type = ast::entity_aspect_e::OPEN;
        } else {
            node->unit_ref = entity_aspect->unit_ref()->getText();
            if(entity_aspect->KW_ENTITY()) {
                node->type = ast::entity_aspect_e::ENTITY;
                if(auto identifier = entity_aspect->identifier())
                    node->identifier = get_identifier(identifier);
            } else if(entity_aspect->KW_CONFIGURATION())
                node->type = ast::entity_aspect_e::CONFIGURATION;
        }
    }
    if(auto generic_map = ctx->generic_map_aspect())
        node->generic_map = parse(generic_map->association_list(), anf);
    if(auto port_map = ctx->port_map_aspect())
        node->port_map = parse(port_map->association_list(), anf);
    return node;
}

ast::configuration_specification* parse(vhdlParser::Configuration_specificationContext* ctx, ast::ast_node_factory& anf) {
    // configuration_specification:
    //       simple_configuration_specification
    //       | compound_configuration_specification
    // ;
    auto node = anf.create<ast::configuration_specification>(ctx);
    if(auto simple = ctx->simple_configuration_specification()) {
        node->component_spec = parse(simple->component_specification(), anf);
        node->binding = parse(simple->binding_indication(), anf);
    } else if(auto compound = ctx->compound_configuration_specification()) {
        node->component_spec = parse(compound->component_specification(), anf);
        node->binding = parse(compound->binding_indication(), anf);
    }
    return node;
}

std::vector<ast::association_element*> parse(vhdlParser::Association_listContext* ctx, ast::ast_node_factory& anf) {
    // association_list:
    //     LPAREN association_element ( COMMA association_element )* RPAREN
    // ;
    std::vector<ast::association_element*> associations;
    for(auto elem : ctx->association_element()) {
        auto assoc = anf.create<ast::association_element>(elem);
        if(auto formal_part = elem->formal_part()) {
            assoc->formal_name = formal_part->name(0)->getText();
            if(formal_part->name().size() > 1)
                assoc->formal_paren_name = formal_part->name(1)->getText();
        }
        if(auto actual_part = elem->actual_part()) {
            if(auto n = actual_part->name())
                assoc->actual_name = n->getText();
            assoc->act_designator = anf.create<ast::actual_designator>(actual_part);
            auto act_ctx = actual_part->actual_designator();
            assoc->act_designator->is_inertial = act_ctx->KW_INERTIAL();
            if(auto e = act_ctx->expression())
                assoc->act_designator->expr = parse(e, anf);
            if(auto i = act_ctx->subtype_indication())
                assoc->act_designator->indication = parse(i, anf);
            assoc->act_designator->is_open = act_ctx->KW_OPEN();
            if(auto* name = actual_part->name()) {
                // A single-argument function can be parsed as an actual-part conversion.
                auto* argument = anf.create<ast::association_element>(actual_part);
                argument->act_designator = assoc->act_designator;
                auto* call = anf.create<ast::name_node>(actual_part);
                call->kind = ast::name_kind_e::CALL;
                call->prefix = parse(name, anf);
                call->arguments = anf.create<ast::name_arguments>(actual_part);
                call->arguments->associations.push_back(argument);
                auto* expression = anf.create<ast::simple_expression>(actual_part);
                expression->kind = ast::simple_expression_kind_e::PRIMARY;
                expression->first_primary = call;
                assoc->act_designator = anf.create<ast::actual_designator>(actual_part);
                assoc->act_designator->expr = expression;
            }
        }
        associations.push_back(assoc);
    }
    return associations;
}
ast::aggregate* parse(vhdl_antlr::vhdlParser::AggregateContext* ctx, ast::ast_node_factory& anf) {
    // aggregate:
    //       LPAREN element_association ( COMMA element_association )* RPAREN
    // ;
    auto n = anf.create<ast::aggregate>(ctx);
    for(auto* element : ctx->element_association()) {
        auto association = anf.create<ast::element_association>(element);
        if(element->choices())
            association->choices = parse(element->choices(), anf);
        association->expr = parse(element->expression(), anf);
        n->elem_assoc.push_back(association);
    }
    return n;
}

bool is_character_literal_name(vhdlParser::NameContext* ctx) {
    return ctx && ctx->name_literal() && ctx->name_literal()->CHARACTER_LITERAL();
}

ast::primary_item parse(vhdlParser::Numeric_literalContext* ctx, ast::ast_node_factory& anf) {
    // numeric_literal: // name there means name of unit, but there is ambiguity with any other name
    //       DECIMAL_LITERAL (name)?
    //       | BASED_LITERAL (name)?
    //       | name
    // ;
    if(ctx->name() && !ctx->DECIMAL_LITERAL() && !ctx->BASED_LITERAL()) {
        if(!is_character_literal_name(ctx->name()))
            return parse(ctx->name(), anf);
    }

    auto n = anf.create<ast::literal_node>(ctx);
    n->text = get_text(ctx);
    return n;
}

ast::primary_item parse(vhdl_antlr::vhdlParser::PrimaryContext* ctx, ast::ast_node_factory& anf) {
    // primary:
    //       numeric_literal        // 1      // [attention] numeric literal also contains name
    //                              //             name can contain string and char
    //       | BIT_STRING_LITERAL   // 2
    //       | KW_NULL              // 3
    //       | allocator            // 4
    //       | aggregate            // 5
    //       | qualified_expression // 7
    // ;
    if(auto nl = ctx->numeric_literal()) {
        return parse(nl, anf);
    }
    if(auto nl = ctx->BIT_STRING_LITERAL()) {
        auto n = anf.create<ast::literal_node>(ctx);
        n->text = nl->getText();
        return n;
    }
    if(auto nl = ctx->KW_NULL()) {
        auto n = anf.create<ast::literal_node>(ctx);
        n->text = nl->getText();
        return n;
    }
    if(auto alloc = ctx->allocator()) {
        auto n = anf.create<ast::allocator>(alloc);
        if(auto stic = alloc->subtype_indication()) {
            auto sti = anf.create<ast::subtype_indication>(stic);
            if(auto resolution = stic->resolution_indication())
                sti->resolution = parse(resolution, anf);
            sti->type = parse(stic->type_mark(), anf);
            if(auto constraint = stic->constraint())
                sti->constr = parse(constraint, anf);
            n->si = sti;
        }
        if(auto qe = alloc->qualified_expression()) {
            n->qe = anf.create<ast::qualified_expression>(qe);
            n->qe->type = parse(qe->type_mark(), anf);
            n->qe->aggr = parse(qe->aggregate(), anf);
        }
        return n;
    }
    if(auto aggr = ctx->aggregate()) {
        return parse(aggr, anf);
    }
    if(auto qe = ctx->qualified_expression()) {
        auto n = anf.create<ast::qualified_expression>(qe);
        n->type = parse(qe->type_mark(), anf);
        n->aggr = parse(qe->aggregate(), anf);
        return n;
    }
    return ast::primary_item();
}

namespace {
ast::operation_kind_e expression_operator(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char ch) { return std::tolower(ch); });
    if(text == "+")
        return ast::operation_kind_e::PLUS;
    if(text == "-")
        return ast::operation_kind_e::MINUS;
    if(text == "&")
        return ast::operation_kind_e::AMPERSAND;
    if(text == "*")
        return ast::operation_kind_e::MUL;
    if(text == "/")
        return ast::operation_kind_e::DIV;
    if(text == "mod")
        return ast::operation_kind_e::MOD;
    if(text == "rem")
        return ast::operation_kind_e::REM;
    if(text == "**")
        return ast::operation_kind_e::DOUBLESTAR;
    if(text == "abs")
        return ast::operation_kind_e::ABS;
    if(text == "not")
        return ast::operation_kind_e::NOT;
    if(text == "and")
        return ast::operation_kind_e::AND;
    if(text == "or")
        return ast::operation_kind_e::OR;
    if(text == "nand")
        return ast::operation_kind_e::NAND;
    if(text == "nor")
        return ast::operation_kind_e::NOR;
    if(text == "xor")
        return ast::operation_kind_e::XOR;
    if(text == "xnor")
        return ast::operation_kind_e::XNOR;
    if(text == "sll")
        return ast::operation_kind_e::SLL;
    if(text == "srl")
        return ast::operation_kind_e::SRL;
    if(text == "sla")
        return ast::operation_kind_e::SLA;
    if(text == "sra")
        return ast::operation_kind_e::SRA;
    if(text == "rol")
        return ast::operation_kind_e::ROL;
    if(text == "ror")
        return ast::operation_kind_e::ROR;
    if(text == "=")
        return ast::operation_kind_e::EQ;
    if(text == "/=")
        return ast::operation_kind_e::NE;
    if(text == "<")
        return ast::operation_kind_e::LT;
    if(text == "<=")
        return ast::operation_kind_e::CONASGN;
    if(text == ">")
        return ast::operation_kind_e::GT;
    if(text == ">=")
        return ast::operation_kind_e::GE;
    if(text == "?=")
        return ast::operation_kind_e::EQ_MATCH;
    if(text == "?/=")
        return ast::operation_kind_e::NE_MATCH;
    if(text == "?<")
        return ast::operation_kind_e::LT_MATCH;
    if(text == "?<=")
        return ast::operation_kind_e::LE_MATCH;
    if(text == "?>")
        return ast::operation_kind_e::GT_MATCH;
    if(text == "?>=")
        return ast::operation_kind_e::GE_MATCH;
    throw std::logic_error("Unknown expression operator: " + text);
}

ast::simple_expression* primary_expression(vhdlParser::PrimaryContext* ctx, ast::ast_node_factory& anf) {
    auto node = anf.create<ast::simple_expression>(ctx);
    node->kind = ast::simple_expression_kind_e::PRIMARY;
    node->first_primary = parse(ctx, anf);
    return node;
}

ast::simple_expression* parse_factor(vhdlParser::FactorContext* ctx, ast::ast_node_factory& anf) {
    auto node = primary_expression(ctx->primary(0), anf);
    if(ctx->DOUBLESTAR()) {
        node->kind = ast::simple_expression_kind_e::POWER;
        node->op = ast::operation_kind_e::DOUBLESTAR;
        node->secondary_primary = parse(ctx->primary(1), anf);
    } else if(ctx->KW_ABS() || ctx->KW_NOT()) {
        auto prefix = anf.create<ast::simple_expression>(ctx);
        prefix->kind = ast::simple_expression_kind_e::PREFIX;
        prefix->op = expression_operator(ctx->children.front()->getText());
        prefix->operand = node;
        return prefix;
    }
    return node;
}

ast::simple_expression* parse_term(vhdlParser::TermContext* ctx, ast::ast_node_factory& anf) {
    auto node = parse_factor(ctx->factor(0), anf);
    for(size_t i = 1; i < ctx->factor().size(); ++i) {
        auto binary = anf.create<ast::simple_expression>(ctx);
        binary->kind = ast::simple_expression_kind_e::MUL_DIV;
        binary->op = expression_operator(ctx->multiplying_operator(i - 1)->getText());
        binary->lhs = node;
        binary->rhs = parse_factor(ctx->factor(i), anf);
        node = binary;
    }
    return node;
}

ast::expression_item parse_shift(vhdlParser::Shift_expressionContext* ctx, ast::ast_node_factory& anf) {
    ast::expression_item lhs = parse(ctx->simple_expression(0), anf);
    if(!ctx->shift_operator())
        return lhs;
    auto node = anf.create<ast::binary_expression>(ctx);
    node->op = expression_operator(ctx->shift_operator()->getText());
    node->lhs = lhs;
    node->rhs = parse(ctx->simple_expression(1), anf);
    return node;
}

ast::expression_item parse_relation(vhdlParser::RelationContext* ctx, ast::ast_node_factory& anf) {
    auto lhs = parse_shift(ctx->shift_expression(0), anf);
    if(!ctx->relational_operator())
        return lhs;
    auto node = anf.create<ast::binary_expression>(ctx);
    node->op = expression_operator(ctx->relational_operator()->getText());
    node->lhs = lhs;
    node->rhs = parse_shift(ctx->shift_expression(1), anf);
    return node;
}
} // namespace

ast::simple_expression* parse(vhdlParser::Simple_expressionContext* ctx, ast::ast_node_factory& anf) {
    // simple_expression:
    //       primary ( DOUBLESTAR primary )?
    //       | ( KW_ABS | KW_NOT | logical_operator) simple_expression
    //       | simple_expression multiplying_operator simple_expression
    //       | sign simple_expression
    //       | simple_expression adding_operator simple_expression
    // ;
    auto node = parse_term(ctx->term(0), anf);
    if(ctx->sign()) {
        auto prefix = anf.create<ast::simple_expression>(ctx);
        prefix->kind = ast::simple_expression_kind_e::PREFIX;
        prefix->op = ctx->sign()->PLUS() ? ast::operation_kind_e::SIGN_PLUS : ast::operation_kind_e::SIGN_MINUS;
        prefix->operand = node;
        node = prefix;
    }
    for(size_t i = 1; i < ctx->term().size(); ++i) {
        auto binary = anf.create<ast::simple_expression>(ctx);
        binary->kind = ast::simple_expression_kind_e::ADD_SUB;
        binary->op = expression_operator(ctx->adding_operator(i - 1)->getText());
        binary->lhs = node;
        binary->rhs = parse_term(ctx->term(i), anf);
        node = binary;
    }
    return node;
}

ast::expression_item parse(vhdlParser::ExpressionContext* ctx, ast::ast_node_factory& anf) {
    // expression:
    //       COND_OP primary
    //       | simple_expression
    //       | expression shift_operator expression
    //       | expression relational_operator expression
    //       | expression logical_operator expression
    // ;
    if(ctx->COND_OP()) {
        auto node = anf.create<ast::conditional_primary>(ctx);
        node->prim = parse(ctx->primary(), anf);
        return node;
    }
    if(ctx->logical_operator()) {
        auto node = anf.create<ast::simple_expression>(ctx);
        node->kind = ast::simple_expression_kind_e::PREFIX;
        node->op = expression_operator(ctx->logical_operator()->getText());
        node->operand = primary_expression(ctx->primary(), anf);
        return node;
    }
    auto lhs = parse_relation(ctx->relation(0), anf);
    for(size_t i = 1; i < ctx->relation().size(); ++i) {
        auto node = anf.create<ast::binary_expression>(ctx);
        node->op = expression_operator(ctx->children[2 * i - 1]->getText());
        node->lhs = lhs;
        node->rhs = parse_relation(ctx->relation(i), anf);
        lhs = node;
    }
    return lhs;
}

ast::expression_item parse(vhdlParser::ConditionContext* ctx, ast::ast_node_factory& anf) {
    // condition: expression;
    return parse(ctx->expression(), anf);
}

std::vector<ast::interface_constant_declaration*> parse(vhdlParser::Interface_constant_declarationContext* ctx,
                                                        ast::ast_node_factory& anf) {
    // interface_constant_declaration:
    //       KW_CONSTANT identifier_list COLON ( KW_IN )? subtype_indication ( VARASGN expression )?
    // ;
    std::vector<ast::interface_constant_declaration*> res;
    for(auto id : ctx->identifier_list()->identifier()) {
        auto node = anf.create<ast::interface_constant_declaration>(id);
        node->identifier = get_identifier(id);
        node->is_in = ctx->KW_IN() != nullptr;
        node->subtype_indic = parse(ctx->subtype_indication(), anf);
        if(auto expr = ctx->expression())
            node->expression = parse(expr, anf);
        res.push_back(node);
    }
    return res;
}

std::vector<ast::interface_signal_declaration*> parse(vhdlParser::Interface_signal_declarationContext* ctx, ast::ast_node_factory& anf) {
    // interface_signal_declaration:
    //       ( KW_SIGNAL )? identifier_list COLON ( signal_mode )? subtype_indication ( KW_BUS )? ( VARASGN expression )?
    // ;
    std::vector<ast::interface_signal_declaration*> res;
    for(auto id : ctx->identifier_list()->identifier()) {
        auto node = anf.create<ast::interface_signal_declaration>(id);
        node->identifier = get_identifier(id);
        if(auto mode = ctx->signal_mode()) {
            if(mode->KW_IN())
                node->signal_mode = ast::signal_mode_e::IN;
            else if(mode->KW_OUT())
                node->signal_mode = ast::signal_mode_e::OUT;
            else if(mode->KW_INOUT())
                node->signal_mode = ast::signal_mode_e::INOUT;
            else if(mode->KW_BUFFER())
                node->signal_mode = ast::signal_mode_e::BUFFER;
            else if(mode->KW_LINKAGE())
                node->signal_mode = ast::signal_mode_e::LINKAGE;
        }
        node->subtype_indic = parse(ctx->subtype_indication(), anf);
        node->is_bus = ctx->KW_BUS() != nullptr;
        if(auto expr = ctx->expression())
            node->expression = parse(expr, anf);
        res.push_back(node);
    }
    return res;
}

std::vector<ast::interface_variable_declaration*> parse(vhdlParser::Interface_variable_declarationContext* ctx,
                                                        ast::ast_node_factory& anf) {
    // interface_variable_declaration:
    //       KW_VARIABLE identifier_list COLON ( signal_mode )? subtype_indication ( VARASGN expression )?
    // ;
    std::vector<ast::interface_variable_declaration*> res;
    for(auto id : ctx->identifier_list()->identifier()) {
        auto node = anf.create<ast::interface_variable_declaration>(id);
        node->identifier = get_identifier(id);
        if(auto mode = ctx->signal_mode()) {
            if(mode->KW_IN())
                node->signal_mode = ast::signal_mode_e::IN;
            else if(mode->KW_OUT())
                node->signal_mode = ast::signal_mode_e::OUT;
            else if(mode->KW_INOUT())
                node->signal_mode = ast::signal_mode_e::INOUT;
            else if(mode->KW_BUFFER())
                node->signal_mode = ast::signal_mode_e::BUFFER;
            else if(mode->KW_LINKAGE())
                node->signal_mode = ast::signal_mode_e::LINKAGE;
        }
        node->subtype_indic = parse(ctx->subtype_indication(), anf);
        if(auto expr = ctx->expression())
            node->expression = parse(expr, anf);
        res.push_back(node);
    }
    return res;
}

std::vector<ast::interface_file_declaration*> parse(vhdlParser::Interface_file_declarationContext* ctx, ast::ast_node_factory& anf) {
    // interface_file_declaration:
    //       KW_FILE identifier_list COLON subtype_indication
    // ;
    std::vector<ast::interface_file_declaration*> res;
    for(auto id : ctx->identifier_list()->identifier()) {
        auto node = anf.create<ast::interface_file_declaration>(id);
        node->identifier = get_identifier(id);
        node->subtype_indic = parse(ctx->subtype_indication(), anf);
        res.push_back(node);
    }
    return res;
}

ast::interface_type_declaration* parse(vhdlParser::Interface_type_declarationContext* ctx, ast::ast_node_factory& anf) {
    // interface_type_declaration:
    //       interface_incomplete_type_declaration
    // ;
    auto node = anf.create<ast::interface_type_declaration>(ctx);
    node->identifier = get_identifier(ctx->interface_incomplete_type_declaration()->identifier());
    return node;
}

static void append_interface_declaration_items(std::vector<ast::interface_declaration_item>& target, vhdlParser::Interface_listContext* ctx,
                                               ast::ast_node_factory& anf) {
    if(!ctx)
        return;
    const auto& elems = ctx->interface_element();
    target.reserve(target.size() + elems.size());
    for(auto elem : elems) {
        auto items = parse(elem, anf);
        target.insert(target.end(), items.begin(), items.end());
    }
}

ast::interface_procedure_specification* parse(vhdlParser::Interface_procedure_specificationContext* ctx, ast::ast_node_factory& anf) {
    // interface_procedure_specification:
    //       KW_PROCEDURE designator
    //           ( ( KW_PARAMETER )? LPAREN formal_parameter_list RPAREN )?
    // ;
    auto node = anf.create<ast::interface_procedure_specification>(ctx);
    node->designator = get_designator(ctx->designator());
    node->is_parameter = ctx->KW_PARAMETER() != nullptr;
    if(auto params = ctx->formal_parameter_list())
        append_interface_declaration_items(node->formal_parameter_list, params->interface_list(), anf);
    return node;
}

ast::interface_function_specification* parse(vhdlParser::Interface_function_specificationContext* ctx, ast::ast_node_factory& anf) {
    // interface_function_specification:
    //       ( KW_PURE | KW_IMPURE )? KW_FUNCTION designator
    //           ( ( KW_PARAMETER )? LPAREN formal_parameter_list RPAREN )? KW_RETURN type_mark
    // ;
    auto node = anf.create<ast::interface_function_specification>(ctx);
    node->is_pure = ctx->KW_PURE() != nullptr;
    node->is_impure = ctx->KW_IMPURE() != nullptr;
    node->designator = get_designator(ctx->designator());
    if(auto params = ctx->formal_parameter_list()) {
        for(auto* elem : params->interface_list()->interface_element()) {
            auto items = parse_function_parameter(elem, anf);
            node->formal_parameter_list.insert(node->formal_parameter_list.end(), items.begin(), items.end());
        }
    }
    node->return_type_mark = parse(ctx->type_mark(), anf);
    return node;
}

ast::interface_subprogram_declaration* parse(vhdlParser::Interface_subprogram_declarationContext* ctx, ast::ast_node_factory& anf) {
    // interface_subprogram_declaration:
    //       interface_subprogram_specification ( KW_IS interface_subprogram_default )?
    // ;
    auto node = anf.create<ast::interface_subprogram_declaration>(ctx);
    auto spec = ctx->interface_subprogram_specification();
    if(auto procedure = spec->interface_procedure_specification())
        node->nterface_subprogram_specification = parse(procedure, anf);
    else if(auto function = spec->interface_function_specification())
        node->nterface_subprogram_specification = parse(function, anf);
    if(auto default_spec = ctx->interface_subprogram_default()) {
        node->is_box = default_spec->BOX() != nullptr;
        if(auto name = default_spec->name())
            node->interface_subprogram_default = parse(name, anf);
    }
    return node;
}

ast::interface_package_declaration* parse(vhdlParser::Interface_package_declarationContext* ctx, ast::ast_node_factory& anf) {
    // interface_package_declaration:
    //       KW_PACKAGE identifier KW_IS KW_NEW name interface_package_generic_map_aspect
    // ;
    auto node = anf.create<ast::interface_package_declaration>(ctx);
    node->identifier = get_identifier(ctx->identifier());
    node->name = parse(ctx->name(), anf);
    auto map = ctx->interface_package_generic_map_aspect();
    if(auto generic_map = map->generic_map_aspect())
        node->generic_map_aspect = parse(generic_map->association_list(), anf);
    else if(map->BOX())
        node->map_type = ast::generic_map_aspect_e::BOX;
    else if(map->KW_DEFAULT())
        node->map_type = ast::generic_map_aspect_e::DEFAULT;
    return node;
}

std::vector<ast::interface_declaration_item> parse(vhdlParser::Interface_elementContext* i, ast::ast_node_factory& anf) {
    // interface_element: interface_declaration;
    // interface_declaration:
    //       interface_object_declaration
    //       | interface_type_declaration
    //       | interface_subprogram_declaration
    //       | interface_package_declaration
    // ;
    // interface_object_declaration:
    //       interface_constant_declaration
    //       | interface_signal_declaration
    //       | interface_variable_declaration
    //       | interface_file_declaration
    // ;
    // interface_type_declaration:
    //       interface_incomplete_type_declaration
    // ;
    // interface_incomplete_type_declaration: KW_TYPE identifier;
    // interface_subprogram_declaration:
    //       interface_subprogram_specification ( KW_IS interface_subprogram_default )?
    // ;
    // interface_package_declaration:
    //       KW_PACKAGE identifier KW_IS KW_NEW name interface_package_generic_map_aspect
    // ;
    // interface_constant_declaration:
    //       KW_CONSTANT identifier_list COLON ( KW_IN )? subtype_indication ( VARASGN expression )?
    // ;
    //  interface_signal_declaration:
    //       ( KW_SIGNAL )? identifier_list COLON ( signal_mode )? subtype_indication ( KW_BUS )? ( VARASGN expression )?
    // ;
    // interface_variable_declaration:
    //       KW_VARIABLE identifier_list COLON ( signal_mode )? subtype_indication ( VARASGN expression )?
    // ;
    // interface_file_declaration:
    //       KW_FILE identifier_list COLON subtype_indication
    // ;
    if(auto o = i->interface_declaration()->interface_object_declaration()) {
        if(auto c = o->interface_constant_declaration()) {
            std::vector<ast::interface_declaration_item> res;
            auto items = parse(c, anf);
            res.insert(res.end(), items.begin(), items.end());
            return res;
        } else if(auto s = o->interface_signal_declaration()) {
            std::vector<ast::interface_declaration_item> res;
            auto items = parse(s, anf);
            res.insert(res.end(), items.begin(), items.end());
            return res;
        } else if(auto v = o->interface_variable_declaration()) {
            std::vector<ast::interface_declaration_item> res;
            auto items = parse(v, anf);
            res.insert(res.end(), items.begin(), items.end());
            return res;
        } else if(auto f = o->interface_file_declaration()) {
            std::vector<ast::interface_declaration_item> res;
            auto items = parse(f, anf);
            res.insert(res.end(), items.begin(), items.end());
            return res;
        }
    } else if(auto t = i->interface_declaration()->interface_type_declaration()) {
        return {parse(t, anf)};
    } else if(auto d = i->interface_declaration()->interface_subprogram_declaration()) {
        return {parse(d, anf)};
    } else if(auto p = i->interface_declaration()->interface_package_declaration()) {
        return {parse(p, anf)};
    }
    throw std::runtime_error("Unsupported interface_element");
}

std::vector<ast::disconnection_specification*> parse(vhdlParser::Disconnection_specificationContext* ctx, ast::ast_node_factory& anf) {
    // disconnection_specification:
    //       KW_DISCONNECT guarded_signal_specification KW_AFTER expression SEMI
    // ;
    auto spec = ctx->guarded_signal_specification();
    auto signal_list = spec->signal_list();
    if(signal_list->KW_OTHERS()) {
        auto node = anf.create<ast::disconnection_specification>(signal_list);
        node->type = parse(spec->type_mark(), anf);
        node->after_expression = parse(ctx->expression(), anf);
        node->signal_name = signal_list->KW_OTHERS()->getText();
        return {node};
    } else if(signal_list->KW_ALL()) {
        auto node = anf.create<ast::disconnection_specification>(signal_list);
        node->type = parse(spec->type_mark(), anf);
        node->after_expression = parse(ctx->expression(), anf);
        node->signal_name = signal_list->KW_ALL()->getText();
        return {node};
    } else {
        std::vector<ast::disconnection_specification*> res;
        for(auto name : signal_list->name()) {
            auto node = anf.create<ast::disconnection_specification>(name);
            node->type = parse(spec->type_mark(), anf);
            node->after_expression = parse(ctx->expression(), anf);
            node->signal_name = name->getText();
            res.push_back(node);
        }
        return res;
    }
    throw std::runtime_error("Unsupported signal_list element");
}

std::vector<ast::entity_declarative_item> parse(vhdlParser::Entity_declarative_itemContext* e, ast::ast_node_factory& anf) {
    // entity_declarative_item:
    //       signal_declaration
    //       | process_declarative_item
    //       | disconnection_specification
    // ;
    std::vector<ast::entity_declarative_item> res;
    if(auto sig = e->signal_declaration()) {
        auto elems = parse(sig, anf);
        res.insert(res.end(), elems.begin(), elems.end());
    } else if(auto p = e->process_declarative_item()) {
        for(auto item : parse(p, anf))
            std::visit([&res](auto value) { res.emplace_back(value); }, item);
    } else if(auto d = e->disconnection_specification()) {
        for(auto item : parse(d, anf))
            res.emplace_back(item);
    }
    return res;
}

std::vector<ast::block_declarative_item> parse(vhdlParser::Block_declarative_itemContext* b, ast::ast_node_factory& anf) {
    // block_declarative_item:
    //       entity_declarative_item
    //       | component_declaration
    //       | configuration_specification
    // ;
    std::vector<ast::block_declarative_item> res;
    if(auto e = b->entity_declarative_item()) {
        auto decl = parse(e, anf);
        auto token = b->getToken(0, 0);

        res.reserve(res.size() + decl.size());
        for(const auto& elem : decl) {
            std::visit([&res](const auto& value) { res.emplace_back(value); }, elem);
        }
    } else if(auto c = b->component_declaration()) {
        res.emplace_back(parse(c, anf));
    } else if(auto c = b->configuration_specification()) {
        res.emplace_back(parse(c, anf));
    }
    return res;
}

void parse(vhdlParser::Generate_statement_bodyContext* ctx, ast::generate_statement_body& body, ast::ast_node_factory& anf) {
    // generate_statement_body:
    //     ( block_declarative_item*
    //       KW_BEGIN
    //         ( concurrent_statement )*
    //      )
    //      | ( concurrent_statement )*
    // ;
    body.has_begin = ctx->KW_BEGIN() != nullptr;
    body.has_end = ctx->KW_END() != nullptr;
    if(ctx->label())
        body.end_label = get_identifier(ctx->label()->identifier());
    for(auto b : ctx->block_declarative_item()) {
        auto items = parse(b, anf);
        body.block_declarative_items.insert(body.block_declarative_items.end(), items.begin(), items.end());
    }
    for(auto c : ctx->concurrent_statement()) {
        body.concurrent_statements.emplace_back(parse(c, anf));
    }
}

void parse(vhdlParser::Generate_statement_body_with_begin_endContext* ctx, ast::generate_statement_body& body, ast::ast_node_factory& anf) {
    // generate_statement_body_with_begin_end:
    //     ( block_declarative_item*
    //       KW_BEGIN
    //         ( concurrent_statement )*
    //       KW_END ( label )? SEMI
    //      )
    //      | ( concurrent_statement )*
    // ;
    body.has_begin = ctx->KW_BEGIN() != nullptr;
    body.has_end = ctx->KW_END() != nullptr;
    if(ctx->label())
        body.end_label = get_identifier(ctx->label()->identifier());
    for(auto b : ctx->block_declarative_item()) {
        auto items = parse(b, anf);
        body.block_declarative_items.insert(body.block_declarative_items.end(), items.begin(), items.end());
    }
    for(auto c : ctx->concurrent_statement()) {
        body.concurrent_statements.emplace_back(parse(c, anf));
    }
}

std::vector<ast::choice_item> parse(vhdlParser::ChoicesContext* ctx, ast::ast_node_factory& anf) {
    // choices: choice ( BAR choice )*;
    std::vector<ast::choice_item> res;
    for(auto choice_ctx : ctx->choice()) {
        if(auto simple_expression = choice_ctx->simple_expression())
            res.push_back(parse(simple_expression, anf));
        else if(auto discrete_range = choice_ctx->discrete_range()) {
            auto parsed_range = parse(discrete_range, anf);
            std::visit([&res](auto item) { res.emplace_back(item); }, parsed_range);
        } else if(choice_ctx->KW_OTHERS()) {
            auto n = anf.create<ast::literal_node>(choice_ctx);
            n->text = "OTHERS";
            res.push_back(n);
        }
    }
    return res;
}

ast::design_file* parse(vhdlParser::Design_fileContext* ctx, ast::ast_node_factory& anf) {
    // design_file
    // : ( design_unit )* EOF
    // ;
    auto node = anf.create<ast::design_file>(ctx);
    for(auto u : ctx->design_unit()) {
        // : context_clause library_unit
        // ;
        // context_clause: ( context_item )*;
        // context_item:
        //     library_clause
        //     | use_clause
        //     | context_reference
        // ;
        if(auto context = u->context_clause()) {
            for(auto ctx : context->context_item()) {
                if(auto n = ctx->library_clause())
                    node->units.emplace_back(parse(n, anf));
                else if(auto n = ctx->use_clause())
                    node->units.emplace_back(parse(n, anf));
                else if(auto n = ctx->context_reference())
                    node->units.emplace_back(parse(n, anf));
            }
        }
        auto lib_unit = u->library_unit();
        // library_unit:
        //     primary_unit
        //     | secondary_unit
        // ;
        if(auto prim_unit = lib_unit->primary_unit()) {
            // primary_unit:
            //     entity_declaration
            //     | configuration_declaration
            //     | package_declaration
            //     | package_instantiation_declaration
            //     | context_declaration
            // ;
            if(auto n = prim_unit->entity_declaration()) {
                node->units.emplace_back(parse(n, anf));
            } else if(auto n = prim_unit->configuration_declaration()) {
                node->units.emplace_back(parse(n, anf));
            } else if(auto n = prim_unit->package_declaration()) {
                node->units.emplace_back(parse(n, anf));
            } else if(auto n = prim_unit->package_instantiation_declaration()) {
                node->units.emplace_back(parse(n, anf));
            } else if(auto n = prim_unit->context_declaration()) {
                node->units.emplace_back(parse(n, anf));
            }
        } else if(auto sec_unit = lib_unit->secondary_unit()) {
            // secondary_unit:
            //     architecture_body
            //     | package_body
            // ;
            if(auto n = sec_unit->architecture_body()) {
                node->units.emplace_back(parse(n, anf));
            } else if(auto n = sec_unit->package_body()) {
                node->units.emplace_back(parse(n, anf));
            }
        }
    }
    return node;
}

ast::library_clause* parse(vhdlParser::Library_clauseContext* ctx, ast::ast_node_factory& anf) {
    // library_clause: KW_LIBRARY logical_name_list SEMI;
    // logical_name_list: identifier_list;
    // identifier_list: identifier ( COMMA identifier )*;
    auto n = anf.create<ast::library_clause>(ctx);
    auto l = ctx->logical_name_list()->identifier_list()->identifier();
    std::transform(l.begin(), l.end(), std::back_insert_iterator(n->names), get_identifier);
    return n;
}

ast::use_clause* parse(vhdlParser::Use_clauseContext* ctx, ast::ast_node_factory& anf) {
    // use_clause:
    //     KW_USE selected_name (COMMA selected_name)* SEMI
    // ;
    // selected_name:
    //       identifier (DOT suffix)*
    // ;
    // suffix:
    //     name_literal
    //     | KW_ALL
    // ;
    auto n = anf.create<ast::use_clause>(ctx);
    auto l = ctx->selected_name();
    std::transform(l.begin(), l.end(), std::back_insert_iterator(n->clauses), [&anf](vhdlParser::Selected_nameContext* ctx) {
        auto pkg = anf.create<ast::used_package>(ctx);
        pkg->identifier = get_identifier(ctx->identifier());
        for(auto s : ctx->suffix())
            if(s->KW_ALL())
                pkg->suffixes.push_back("all");
            else
                pkg->suffixes.push_back(get_literal(s->name_literal()));
        return pkg;
    });
    return n;
}

ast::component_declaration* parse(vhdlParser::Component_declarationContext* ctx, ast::ast_node_factory& anf) {
    // component_declaration:
    //       KW_COMPONENT identifier ( KW_IS )?
    //           ( generic_clause )?
    //           ( port_clause )?
    //       KW_END KW_COMPONENT ( identifier )? SEMI
    // ;
    auto node = anf.create<ast::component_declaration>(ctx);
    node->identifier = get_identifier(ctx->identifier(0));
    if(auto generic_clause = ctx->generic_clause()) {
        for(auto elem : generic_clause->generic_list()->interface_list()->interface_element()) {
            auto items = parse_generic_element(elem, anf);
            node->generic_list.insert(node->generic_list.end(), items.begin(), items.end());
        }
    }
    if(auto port_clause = ctx->port_clause()) {
        for(auto elem : port_clause->port_list()->interface_list()->interface_element()) {
            auto items = parse(elem, anf);
            node->port_list.insert(node->port_list.end(), items.begin(), items.end());
        }
    }
    return node;
}

static std::vector<ast::interface_declaration_item> parse_function_parameter(vhdlParser::Interface_elementContext* ctx,
                                                                             ast::ast_node_factory& anf) {
    auto items = parse(ctx, anf);
    auto* object = ctx->interface_declaration()->interface_object_declaration();
    auto* signal = object ? object->interface_signal_declaration() : nullptr;
    // The grammar accepts an omitted object class as a signal; function inputs default to constants.
    if(signal && !signal->KW_SIGNAL() && (!signal->signal_mode() || signal->signal_mode()->KW_IN())) {
        for(auto& item : items) {
            auto* input = std::get<ast::interface_signal_declaration*>(item);
            auto* constant = anf.create<ast::interface_constant_declaration>(ctx);
            constant->identifier = input->identifier;
            constant->is_in = true;
            constant->subtype_indic = input->subtype_indic;
            constant->expression = input->expression;
            item = constant;
        }
    }
    return items;
}

static std::vector<ast::interface_declaration_item> parse_generic_element(vhdlParser::Interface_elementContext* ctx,
                                                                          ast::ast_node_factory& anf) {
    return parse_function_parameter(ctx, anf);
}

ast::subprogram_declaration* parse(vhdlParser::Subprogram_specificationContext* ctx, ast::ast_node_factory& anf) {
    // subprogram_specification:
    //     procedure_specification
    //     | function_specification
    // ;
    auto node = anf.create<ast::subprogram_declaration>(ctx);
    if(auto procedure = ctx->procedure_specification()) {
        node->is_function = false;
        node->is_parameter = procedure->KW_PARAMETER() != nullptr;
        node->designator = get_designator(procedure->designator());
        if(auto header = procedure->subprogram_header()) {
            for(auto elem : header->generic_list()->interface_list()->interface_element()) {
                auto items = parse_generic_element(elem, anf);
                node->generic_list.insert(node->generic_list.end(), items.begin(), items.end());
            }
            if(auto generic_map = header->generic_map_aspect())
                node->generic_map = parse(generic_map->association_list(), anf);
        }
        if(auto params = procedure->formal_parameter_list()) {
            for(auto elem : params->interface_list()->interface_element()) {
                auto items = parse(elem, anf);
                node->parameter_list.insert(node->parameter_list.end(), items.begin(), items.end());
            }
        }
    } else if(auto function = ctx->function_specification()) {
        node->is_function = true;
        node->is_pure = function->KW_PURE() != nullptr;
        node->is_impure = function->KW_IMPURE() != nullptr;
        node->is_parameter = function->KW_PARAMETER() != nullptr;
        node->designator = get_designator(function->designator());
        node->return_type = parse(function->type_mark(), anf);
        if(auto header = function->subprogram_header()) {
            for(auto elem : header->generic_list()->interface_list()->interface_element()) {
                auto items = parse_generic_element(elem, anf);
                node->generic_list.insert(node->generic_list.end(), items.begin(), items.end());
            }
            if(auto generic_map = header->generic_map_aspect())
                node->generic_map = parse(generic_map->association_list(), anf);
        }
        if(auto params = function->formal_parameter_list()) {
            for(auto elem : params->interface_list()->interface_element()) {
                auto items = parse_function_parameter(elem, anf);
                node->parameter_list.insert(node->parameter_list.end(), items.begin(), items.end());
            }
        }
    }
    return node;
}

ast::subprogram_declaration* parse(vhdlParser::Subprogram_declarationContext* ctx, ast::ast_node_factory& anf) {
    return parse(ctx->subprogram_specification(), anf);
}

ast::subprogram_instantiation_declaration* parse(vhdlParser::Subprogram_instantiation_declarationContext* ctx, ast::ast_node_factory& anf) {
    // subprogram_instantiation_declaration:
    //       subprogram_kind designator KW_IS KW_NEW name ( signature )?
    //           ( generic_map_aspect )? SEMI
    // ;
    auto node = anf.create<ast::subprogram_instantiation_declaration>(ctx);
    node->designator = get_designator(ctx->designator());
    node->target_name = parse(ctx->name(), anf);
    node->is_function = ctx->subprogram_kind()->KW_FUNCTION() != nullptr;
    if(ctx->signature()) {
        node->signatue = anf.create<ast::signature>(ctx->signature());
        parse(ctx->signature(), node->signatue->type_marks, node->signatue->return_type_mark, anf);
    }
    if(ctx->generic_map_aspect())
        node->generic_map = parse(ctx->generic_map_aspect()->association_list(), anf);
    return node;
}

ast::type_declaration* parse(vhdlParser::Type_declarationContext* ctx, ast::ast_node_factory& anf) {
    // type_declaration:
    //       full_type_declaration
    //       | incomplete_type_declaration
    // ;
    auto node = anf.create<ast::type_declaration>(ctx);
    if(auto full = ctx->full_type_declaration()) {
        node->identifier = get_identifier(full->identifier());
        node->type = parse(full->type_definition(), anf);
    } else if(auto incomplete = ctx->incomplete_type_declaration()) {
        node->identifier = get_identifier(incomplete->identifier());
        node->is_incomplete = true;
    }
    return node;
}

ast::subtype_declaration* parse(vhdlParser::Subtype_declarationContext* ctx, ast::ast_node_factory& anf) {
    // subtype_declaration:
    //       KW_SUBTYPE identifier KW_IS subtype_indication SEMI
    // ;
    auto node = anf.create<ast::subtype_declaration>(ctx);
    node->identifier = get_identifier(ctx->identifier());
    node->indication = parse(ctx->subtype_indication(), anf);
    return node;
}

std::vector<ast::constant_declaration*> parse(vhdlParser::Constant_declarationContext* ctx, ast::ast_node_factory& anf) {
    // constant_declaration:
    //       KW_CONSTANT identifier_list COLON subtype_indication ( VARASGN expression )? SEMI
    // ;
    std::vector<ast::constant_declaration*> res;
    for(auto id : ctx->identifier_list()->identifier()) {
        auto node = anf.create<ast::constant_declaration>(id);
        node->identifier = get_identifier(id);
        node->indication = parse(ctx->subtype_indication(), anf);
        if(auto expr = ctx->expression())
            node->expr = parse(expr, anf);
        res.push_back(node);
    }
    return res;
}

std::vector<ast::variable_declaration*> parse(vhdlParser::Variable_declarationContext* ctx, ast::ast_node_factory& anf) {
    // variable_declaration:
    //       ( KW_SHARED )? KW_VARIABLE identifier_list COLON subtype_indication ( VARASGN expression )? SEMI
    // ;
    std::vector<ast::variable_declaration*> res;
    for(auto id : ctx->identifier_list()->identifier()) {
        auto node = anf.create<ast::variable_declaration>(id);
        node->shared = ctx->KW_SHARED() != nullptr;
        node->identifier = get_identifier(id);
        node->indication = parse(ctx->subtype_indication(), anf);
        if(auto expr = ctx->expression())
            node->expr = parse(expr, anf);
        res.push_back(node);
    }
    return res;
}

std::vector<ast::file_declaration*> parse(vhdlParser::File_declarationContext* ctx, ast::ast_node_factory& anf) {
    // file_declaration:
    //       KW_FILE identifier_list COLON subtype_indication ( file_open_information )? SEMI
    // ;
    std::vector<ast::file_declaration*> res;
    for(auto id : ctx->identifier_list()->identifier()) {
        auto node = anf.create<ast::file_declaration>(id);
        node->identifier = get_identifier(id);
        node->indication = parse(ctx->subtype_indication(), anf);
        if(auto open_info = ctx->file_open_information()) {
            if(open_info->KW_OUT())
                node->dir = ast::file_open_mode_e::OUT;
            if(open_info->KW_IN())
                node->dir = ast::file_open_mode_e::IN;
            if(open_info->KW_OPEN())
                node->open_expression = parse(open_info->expression(), anf);
            if(auto logical_name = open_info->file_logical_name())
                node->file_logical_name = parse(logical_name->expression(), anf);
        }
        res.push_back(node);
    }
    return res;
}

ast::alias_declaration* parse(vhdlParser::Alias_declarationContext* ctx, ast::ast_node_factory& anf) {
    // alias_declaration:
    //       KW_ALIAS alias_designator ( COLON subtype_indication )? KW_IS name ( signature )? SEMI
    // ;
    auto node = anf.create<ast::alias_declaration>(ctx);
    node->alias_designator = ctx->alias_designator()->getText();
    if(auto indic = ctx->subtype_indication())
        node->indication = parse(indic, anf);
    node->name = ctx->name()->getText();
    if(auto signature = ctx->signature()) {
        node->signatue = anf.create<ast::signature>(signature);
        parse(signature, node->signatue->type_marks, node->signatue->return_type_mark, anf);
    }
    return node;
}

ast::attribute_declaration* parse(vhdlParser::Attribute_declarationContext* ctx, ast::ast_node_factory& anf) {
    // attribute_declaration:
    //       KW_ATTRIBUTE identifier COLON type_mark SEMI
    // ;
    auto node = anf.create<ast::attribute_declaration>(ctx);
    node->identifier = get_identifier(ctx->identifier());
    node->type = parse(ctx->type_mark(), anf);
    return node;
}

ast::entity_class_e parse(vhdlParser::Entity_classContext* ctx) {
    // entity_class:
    //       KW_ENTITY
    //       | KW_ARCHITECTURE
    //       | KW_CONFIGURATION
    //       | KW_PROCEDURE
    //       | KW_FUNCTION
    //       | KW_PACKAGE
    //       | KW_TYPE
    //       | KW_SUBTYPE
    //       | KW_CONSTANT
    //       | KW_SIGNAL
    //       | KW_VARIABLE
    //       | KW_COMPONENT
    //       | KW_LABEL
    //       | KW_LITERAL
    //       | KW_UNITS
    //       | KW_GROUP
    //       | KW_FILE
    //       | KW_PROPERTY
    //       | KW_SEQUENCE
    // ;
    if(ctx->KW_ENTITY())
        return ast::entity_class_e::ENTITY;
    if(ctx->KW_ARCHITECTURE())
        return ast::entity_class_e::ARCHITECTURE;
    if(ctx->KW_CONFIGURATION())
        return ast::entity_class_e::CONFIGURATION;
    if(ctx->KW_PROCEDURE())
        return ast::entity_class_e::PROCEDURE;
    if(ctx->KW_FUNCTION())
        return ast::entity_class_e::FUNCTION;
    if(ctx->KW_PACKAGE())
        return ast::entity_class_e::PACKAGE;
    if(ctx->KW_TYPE())
        return ast::entity_class_e::TYPE;
    if(ctx->KW_SUBTYPE())
        return ast::entity_class_e::SUBTYPE;
    if(ctx->KW_CONSTANT())
        return ast::entity_class_e::CONSTANT;
    if(ctx->KW_SIGNAL())
        return ast::entity_class_e::SIGNAL;
    if(ctx->KW_VARIABLE())
        return ast::entity_class_e::VARIABLE;
    if(ctx->KW_COMPONENT())
        return ast::entity_class_e::COMPONENT;
    if(ctx->KW_LABEL())
        return ast::entity_class_e::LABEL;
    if(ctx->KW_LITERAL())
        return ast::entity_class_e::LITERAL;
    if(ctx->KW_UNITS())
        return ast::entity_class_e::UNITS;
    if(ctx->KW_GROUP())
        return ast::entity_class_e::GROUP;
    if(ctx->KW_FILE())
        return ast::entity_class_e::FILE;
    if(ctx->KW_PROPERTY())
        return ast::entity_class_e::PROPERTY;
    return ast::entity_class_e::SEQUENCE;
}

ast::entity_designator* parse(vhdlParser::Entity_designatorContext* ctx, ast::ast_node_factory& anf) {
    // entity_designator: entity_tag ( signature )?;
    auto node = anf.create<ast::entity_designator>(ctx);
    node->entity_tag = parse(ctx->entity_tag(), anf);
    if(auto signature = ctx->signature()) {
        node->signatue = anf.create<ast::signature>(signature);
        parse(signature, node->signatue->type_marks, node->signatue->return_type_mark, anf);
    }
    return node;
}

ast::attribute_specification* parse(vhdlParser::Attribute_specificationContext* ctx, ast::ast_node_factory& anf) {
    // attribute_specification:
    //       KW_ATTRIBUTE attribute_designator KW_OF entity_specification KW_IS expression SEMI
    // ;
    auto node = anf.create<ast::attribute_specification>(ctx);
    node->attribute_designator = ctx->attribute_designator()->getText();
    if(auto spec = ctx->entity_specification()) {
        if(auto names = spec->entity_name_list()) {
            if(names->KW_OTHERS()) {
                auto n = anf.create<ast::literal_node>(names);
                n->text = names->KW_OTHERS()->getText();
                node->entity_names = n;
            } else if(names->KW_ALL()) {
                auto n = anf.create<ast::literal_node>(names);
                n->text = names->KW_ALL()->getText();
                node->entity_names = n;
            } else {
                auto n = anf.create<ast::entity_designator_list>(names);
                node->entity_names = n;
                n->name_list.reserve(names->entity_designator().size());
                for(auto name : names->entity_designator()) {
                    n->name_list.emplace_back(parse(name, anf));
                }
            }
        }
        node->entity_class = parse(spec->entity_class());
    }
    node->expr = parse(ctx->expression(), anf);
    return node;
}

ast::group_template_declaration* parse(vhdlParser::Group_template_declarationContext* ctx, ast::ast_node_factory& anf) {
    // group_template_declaration:
    //       KW_GROUP identifier KW_IS LPAREN entity_class_entry_list RPAREN SEMI
    // ;
    auto node = anf.create<ast::group_template_declaration>(ctx);
    node->identifier = get_identifier(ctx->identifier());
    if(auto entries = ctx->entity_class_entry_list()) {
        node->entity_class_entry_list.reserve(entries->entity_class_entry().size());
        for(auto entry : entries->entity_class_entry()) {
            auto ast_entry = anf.create<ast::entity_class_entry>(entry);
            ast_entry->entity_class = parse(entry->entity_class());
            ast_entry->is_box = entry->BOX() != nullptr;
            node->entity_class_entry_list.emplace_back(ast_entry);
        }
    }
    return node;
}

ast::group_declaration* parse(vhdlParser::Group_declarationContext* ctx, ast::ast_node_factory& anf) {
    // group_declaration:
    //       KW_GROUP identifier COLON name LPAREN group_constituent_list RPAREN SEMI
    // ;
    auto node = anf.create<ast::group_declaration>(ctx);
    node->identifier = get_identifier(ctx->identifier());
    node->name = get_optional_name(ctx->name());
    if(auto constituents = ctx->group_constituent_list()) {
        node->group_constituent_list.reserve(constituents->group_constituent().size());
        for(auto constituent : constituents->group_constituent())
            node->group_constituent_list.emplace_back(get_optional_name(constituent->name()));
    }
    return node;
}

std::vector<ast::package_body_declarative_item> parse(vhdlParser::Process_or_package_declarative_itemContext* ctx,
                                                      ast::ast_node_factory& anf) {
    // process_or_package_declarative_item:
    //       subprogram_declaration
    //       | subprogram_instantiation_declaration
    //       | package_declaration
    //       | package_instantiation_declaration
    //       | type_declaration
    //       | subtype_declaration
    //       | constant_declaration
    //       | variable_declaration
    //       | file_declaration
    //       | alias_declaration
    //       | attribute_declaration
    //       | attribute_specification
    //       | use_clause
    //       | group_template_declaration
    //       | group_declaration
    // ;
    std::vector<ast::package_body_declarative_item> res;
    if(auto item = ctx->subprogram_declaration())
        return {parse(item, anf)};
    if(auto item = ctx->subprogram_instantiation_declaration())
        return {parse(item, anf)};
    if(auto item = ctx->package_declaration())
        return {parse(item, anf)};
    if(auto item = ctx->package_instantiation_declaration())
        return {parse(item, anf)};
    if(auto item = ctx->type_declaration())
        return {parse(item, anf)};
    if(auto item = ctx->subtype_declaration())
        return {parse(item, anf)};
    if(auto item = ctx->constant_declaration()) {
        std::vector<ast::package_body_declarative_item> res;
        auto items = parse(item, anf);
        res.insert(res.end(), items.begin(), items.end());
        return res;
    }
    if(auto item = ctx->variable_declaration()) {
        std::vector<ast::package_body_declarative_item> res;
        auto items = parse(item, anf);
        res.insert(res.end(), items.begin(), items.end());
        return res;
    }
    if(auto item = ctx->file_declaration()) {
        std::vector<ast::package_body_declarative_item> res;
        auto items = parse(item, anf);
        res.insert(res.end(), items.begin(), items.end());
        return res;
    }
    if(auto item = ctx->alias_declaration())
        return {parse(item, anf)};
    if(auto item = ctx->attribute_declaration())
        return {parse(item, anf)};
    if(auto item = ctx->attribute_specification())
        return {parse(item, anf)};
    if(auto item = ctx->use_clause())
        return {parse(item, anf)};
    if(auto item = ctx->group_template_declaration())
        return {parse(item, anf)};
    if(auto item = ctx->group_declaration())
        return {parse(item, anf)};
    throw std::runtime_error("Unsupported process_or_package_declarative_item");
}

std::vector<ast::process_declarative_item> parse(vhdlParser::Process_declarative_itemContext* ctx, ast::ast_node_factory& anf) {
    // process_declarative_item:
    //       process_or_package_declarative_item
    //       | subprogram_body
    //       | package_body
    // ;
    if(auto item = ctx->process_or_package_declarative_item()) {
        if(auto decl = item->subprogram_declaration())
            return {parse(decl, anf)};
        if(auto decl = item->subprogram_instantiation_declaration())
            return {parse(decl, anf)};
        if(auto decl = item->package_declaration())
            return {parse(decl, anf)};
        if(auto decl = item->package_instantiation_declaration())
            return {parse(decl, anf)};
        if(auto decl = item->type_declaration())
            return {parse(decl, anf)};
        if(auto decl = item->subtype_declaration())
            return {parse(decl, anf)};
        if(auto decl = item->constant_declaration()) {
            std::vector<ast::package_body_declarative_item> res;
            auto items = parse(decl, anf);
            res.insert(res.end(), items.begin(), items.end());
            return res;
        }
        if(auto decl = item->variable_declaration()) {
            std::vector<ast::package_body_declarative_item> res;
            auto items = parse(decl, anf);
            res.insert(res.end(), items.begin(), items.end());
            return res;
        }
        if(auto decl = item->file_declaration()) {
            std::vector<ast::package_body_declarative_item> res;
            auto items = parse(decl, anf);
            res.insert(res.end(), items.begin(), items.end());
            return res;
        }
        if(auto decl = item->alias_declaration())
            return {parse(decl, anf)};
        if(auto decl = item->attribute_declaration())
            return {parse(decl, anf)};
        if(auto decl = item->attribute_specification())
            return {parse(decl, anf)};
        if(auto decl = item->use_clause())
            return {parse(decl, anf)};
        if(auto decl = item->group_template_declaration())
            return {parse(decl, anf)};
        if(auto decl = item->group_declaration())
            return {parse(decl, anf)};
    }
    if(auto item = ctx->subprogram_body())
        return {parse(item, anf)};
    if(auto item = ctx->package_body())
        return {parse(item, anf)};
    throw std::runtime_error("Unsupported process_declarative_item");
}

std::vector<ast::package_declarative_item> parse(vhdlParser::Package_declarative_itemContext* ctx, ast::ast_node_factory& anf) {
    // package_declarative_item:
    //       process_or_package_declarative_item
    //       | signal_declaration
    //       | component_declaration
    //       | disconnection_specification
    // ;
    if(auto item = ctx->process_or_package_declarative_item()) {
        if(auto decl = item->subprogram_declaration())
            return {parse(decl, anf)};
        if(auto decl = item->subprogram_instantiation_declaration())
            return {parse(decl, anf)};
        if(auto decl = item->package_declaration())
            return {parse(decl, anf)};
        if(auto decl = item->package_instantiation_declaration())
            return {parse(decl, anf)};
        if(auto decl = item->type_declaration())
            return {parse(decl, anf)};
        if(auto decl = item->subtype_declaration())
            return {parse(decl, anf)};
        if(auto decl = item->constant_declaration()) {
            std::vector<ast::package_declarative_item> res;
            auto items = parse(decl, anf);
            res.insert(res.end(), items.begin(), items.end());
            return res;
        }
        if(auto decl = item->variable_declaration()) {
            std::vector<ast::package_declarative_item> res;
            auto items = parse(decl, anf);
            res.insert(res.end(), items.begin(), items.end());
            return res;
        }
        if(auto decl = item->file_declaration()) {
            std::vector<ast::package_declarative_item> res;
            auto items = parse(decl, anf);
            res.insert(res.end(), items.begin(), items.end());
            return res;
        }
        if(auto decl = item->alias_declaration())
            return {parse(decl, anf)};
        if(auto decl = item->attribute_declaration())
            return {parse(decl, anf)};
        if(auto decl = item->attribute_specification())
            return {parse(decl, anf)};
        if(auto decl = item->use_clause())
            return {parse(decl, anf)};
        if(auto decl = item->group_template_declaration())
            return {parse(decl, anf)};
        if(auto decl = item->group_declaration())
            return {parse(decl, anf)};
    }
    if(auto item = ctx->signal_declaration()) {
        std::vector<ast::package_declarative_item> res;
        auto elems = parse(item, anf);
        res.insert(res.end(), elems.begin(), elems.end());
        return res;
    }
    if(auto item = ctx->component_declaration())
        return {parse(item, anf)};
    if(auto item = ctx->disconnection_specification()) {
        std::vector<ast::package_declarative_item> res;
        auto elems = parse(item, anf);
        res.insert(res.end(), elems.begin(), elems.end());
        return res;
    }
    throw std::runtime_error("Unsupported package_declarative_item");
}

ast::context_reference* parse(vhdlParser::Context_referenceContext* ctx, ast::ast_node_factory& anf) {
    // context_reference:
    //     KW_CONTEXT selected_name ( COMMA selected_name )* SEMI
    // ;
    auto node = anf.create<ast::context_reference>(ctx);
    auto selected_names = ctx->selected_name();
    node->selected_names.reserve(selected_names.size());
    for(auto selected_name : selected_names) {
        auto parsed_name = anf.create<ast::selected_name>(selected_name);
        parsed_name->identifier = get_identifier(selected_name->identifier());
        if(!selected_name->suffix().empty()) {
            std::stringstream oss;
            auto suffixes = selected_name->suffix();
            if(suffixes.front()->KW_ALL())
                oss << "all";
            else
                oss << get_literal(suffixes.front()->name_literal());
            for(size_t i = 1; i < suffixes.size(); ++i) {
                if(suffixes[i]->KW_ALL())
                    oss << ".all";
                else
                    oss << "." << get_literal(suffixes[i]->name_literal());
            }
            parsed_name->suffix = oss.str();
        }
        node->selected_names.emplace_back(std::move(parsed_name));
    }
    return node;
}

ast::entity_declaration* parse(vhdlParser::Entity_declarationContext* ctx, ast::ast_node_factory& anf) {
    // entity_declaration:
    //       KW_ENTITY identifier KW_IS
    //           ( generic_clause )?
    //           ( port_clause )?
    //           ( entity_declarative_item )*
    //       ( KW_BEGIN ( entity_statement )* )?
    //       KW_END ( KW_ENTITY )? ( identifier )? SEMI
    // ;
    auto node = anf.create<ast::entity_declaration>(ctx);
    auto token = ctx->getStart();
    auto line = token->getLine();
    auto line_pos = token->getCharPositionInLine();
    auto file = token->getTokenSource()->getSourceName();
    node->identifier = ctx->identifier(0)->getText();
    if(auto generic_clause = ctx->generic_clause()) {
        for(auto elem : generic_clause->generic_list()->interface_list()->interface_element()) {
            auto items = parse_generic_element(elem, anf);
            node->generic_list.insert(node->generic_list.end(), items.begin(), items.end());
        }
    }
    if(auto port_clause = ctx->port_clause()) {
        for(auto elem : port_clause->port_list()->interface_list()->interface_element()) {
            auto items = parse(elem, anf);
            node->port_list.insert(node->port_list.end(), items.begin(), items.end());
        }
    }
    for(auto e : ctx->entity_declarative_item()) {
        auto elements = parse(e, anf);
        node->entity_declarative_items.insert(node->entity_declarative_items.end(), elements.begin(), elements.end());
    }
    for(auto* statement : ctx->entity_statement()) {
        auto body = anf.create<ast::entity_statement>(statement);
        if(statement->label())
            body->label = get_identifier(statement->label()->identifier());
        if(statement->process_statement())
            body->statement = parse(statement->process_statement(), anf);
        else if(statement->concurrent_assertion_statement())
            body->statement = parse(statement->concurrent_assertion_statement(), anf);
        else
            body->statement = parse(statement->concurrent_procedure_call_statement(), anf);
        node->entity_statements.push_back(body);
    }
    return node;
}

ast::generate_specification_item parse(vhdlParser::Generate_specificationContext* ctx, ast::ast_node_factory& anf) {
    // generate_specification:
    //     discrete_range
    //     | expression
    //     | label
    // ;
    if(auto discrete_range = ctx->discrete_range()) {
        return std::visit([](auto value) -> ast::generate_specification_item { return value; }, parse(discrete_range, anf));
    }
    if(auto expression = ctx->expression()) {
        auto parsed = parse(expression, anf);
        return std::visit([](auto value) -> ast::generate_specification_item { return value; }, parsed);
    }
    auto label = anf.create<ast::literal_node>(ctx);
    label->text = get_identifier(ctx->label()->identifier());
    return label;
}

ast::block_specification* parse(vhdlParser::Block_specificationContext* ctx, ast::ast_node_factory& anf) {
    // block_specification:
    //     label ( LPAREN generate_specification RPAREN )?
    // ;
    auto node = anf.create<ast::block_specification>(ctx);
    node->label = get_identifier(ctx->label()->identifier());
    if(auto generate_spec = ctx->generate_specification())
        node->generate_specification = parse(generate_spec, anf);
    return node;
}

ast::block_configuration* parse(vhdlParser::Block_configurationContext* ctx, ast::ast_node_factory& anf);

ast::component_configuration* parse(vhdlParser::Component_configurationContext* ctx, ast::ast_node_factory& anf) {
    // component_configuration:
    //     KW_FOR component_specification
    //         ( binding_indication SEMI )?
    //         ( verification_unit_binding_indication SEMI )*
    //         ( block_configuration )?
    //     KW_END KW_FOR SEMI
    // ;
    auto node = anf.create<ast::component_configuration>(ctx);
    node->component_spec = parse(ctx->component_specification(), anf);
    if(auto binding = ctx->binding_indication())
        node->binding = parse(binding, anf);
    if(auto block_config = ctx->block_configuration())
        node->block_config = parse(block_config, anf);
    return node;
}

ast::block_configuration* parse(vhdlParser::Block_configurationContext* ctx, ast::ast_node_factory& anf) {
    // block_configuration:
    //     KW_FOR block_specification
    //         ( use_clause )*
    //         ( configuration_item )*
    //     KW_END KW_FOR SEMI
    // ;
    auto node = anf.create<ast::block_configuration>(ctx);
    node->block_spec = parse(ctx->block_specification(), anf);
    const auto& use_clauses = ctx->use_clause();
    node->use_clauses.reserve(use_clauses.size());
    for(auto use_clause : use_clauses)
        node->use_clauses.emplace_back(parse(use_clause, anf));
    const auto& configuration_items = ctx->configuration_item();
    node->configuration_items.reserve(configuration_items.size());
    for(auto item : configuration_items) {
        if(auto nested_block = item->block_configuration())
            node->configuration_items.emplace_back(parse(nested_block, anf));
        else if(auto component = item->component_configuration())
            node->configuration_items.emplace_back(parse(component, anf));
    }
    return node;
}

ast::configuration_declaration* parse(vhdlParser::Configuration_declarationContext* ctx, ast::ast_node_factory& anf) {
    // configuration_declaration:
    //     KW_CONFIGURATION identifier KW_OF name KW_IS
    //         ( configuration_declarative_item )*
    //         ( verification_unit_binding_indication SEMI )*
    //         block_configuration
    //     KW_END ( KW_CONFIGURATION )? ( identifier )? SEMI
    // ;
    auto node = anf.create<ast::configuration_declaration>(ctx);
    node->identifier = get_identifier(ctx->identifier(0));
    node->name = ctx->name()->getText();
    const auto& declarative_items = ctx->configuration_declarative_item();
    node->declarative_items.reserve(declarative_items.size());
    for(auto item : declarative_items) {
        if(auto use_clause = item->use_clause())
            node->declarative_items.emplace_back(parse(use_clause, anf));
        else if(auto attribute = item->attribute_specification())
            node->declarative_items.emplace_back(parse(attribute, anf));
        else if(auto group = item->group_declaration())
            node->declarative_items.emplace_back(parse(group, anf));
    }
    node->block_config = parse(ctx->block_configuration(), anf);
    return node;
}

ast::package_declaration* parse(vhdlParser::Package_declarationContext* ctx, ast::ast_node_factory& anf) {
    // package_declaration:
    //       KW_PACKAGE identifier KW_IS
    //           (
    //              generic_clause  ( generic_map_aspect SEMI )?
    //           )?
    //           ( package_declarative_item )*
    //       KW_END ( KW_PACKAGE )? ( identifier )? SEMI
    // ;
    auto node = anf.create<ast::package_declaration>(ctx);
    node->identifier = get_identifier(ctx->identifier(0));
    if(auto generic_clause = ctx->generic_clause()) {
        for(auto elem : generic_clause->generic_list()->interface_list()->interface_element()) {
            auto items = parse_generic_element(elem, anf);
            node->generic_list.insert(node->generic_list.end(), items.begin(), items.end());
        }
    }
    if(auto generic_map = ctx->generic_map_aspect())
        node->generic_map = parse(generic_map->association_list(), anf);
    for(auto item : ctx->package_declarative_item()) {
        auto elems = parse(item, anf);
        node->declarations.insert(node->declarations.end(), elems.begin(), elems.end());
    }
    return node;
}

ast::package_instantiation_declaration* parse(vhdlParser::Package_instantiation_declarationContext* ctx, ast::ast_node_factory& anf) {
    // package_instantiation_declaration:
    //       KW_PACKAGE identifier KW_IS KW_NEW name
    //           ( generic_map_aspect )? SEMI
    // ;
    auto node = anf.create<ast::package_instantiation_declaration>(ctx);
    node->identifier = get_identifier(ctx->identifier());
    node->target_name = parse(ctx->name(), anf);
    if(auto generic_map = ctx->generic_map_aspect())
        node->generic_map = parse(generic_map->association_list(), anf);
    return node;
}

ast::context_declaration* parse(vhdlParser::Context_declarationContext* ctx, ast::ast_node_factory& anf) {
    // context_declaration:
    //     KW_CONTEXT identifier KW_IS
    //         context_clause
    //     KW_END ( KW_CONTEXT )? ( identifier )? SEMI
    // ;
    auto node = anf.create<ast::context_declaration>(ctx);
    node->identifier = get_identifier(ctx->identifier(0));
    auto context_items = ctx->context_clause()->context_item();
    node->context_items.reserve(context_items.size());
    for(auto item : context_items) {
        if(auto library_clause = item->library_clause())
            node->context_items.emplace_back(parse(library_clause, anf));
        else if(auto use_clause = item->use_clause())
            node->context_items.emplace_back(parse(use_clause, anf));
        else if(auto context_reference = item->context_reference())
            node->context_items.emplace_back(parse(context_reference, anf));
    }
    return node;
}

ast::block_statement* parse(vhdlParser::Block_statementContext* ctx, ast::ast_node_factory& anf) {
    // block_statement:
    //      KW_BLOCK ( LPAREN condition RPAREN )? ( KW_IS )?
    //          block_header
    //          ( block_declarative_item )*
    //      KW_BEGIN
    //          ( concurrent_statement )*
    //      KW_END KW_BLOCK ( label )? SEMI
    // ;
    auto node = anf.create<ast::block_statement>(ctx);
    if(auto condition = ctx->condition())
        node->condition = parse(condition->expression(), anf);
    auto header = ctx->block_header();
    if(auto generic_clause = header->generic_clause()) {
        for(auto elem : generic_clause->generic_list()->interface_list()->interface_element()) {
            auto items = parse_generic_element(elem, anf);
            node->generic_list.insert(node->generic_list.end(), items.begin(), items.end());
        }
    }
    if(auto port_clause = header->port_clause()) {
        for(auto elem : port_clause->port_list()->interface_list()->interface_element()) {
            auto items = parse(elem, anf);
            node->port_list.insert(node->port_list.end(), items.begin(), items.end());
        }
    }
    if(auto generic_map = header->generic_map_aspect())
        node->generic_map = parse(generic_map->association_list(), anf);
    if(auto port_map = header->port_map_aspect())
        node->port_map = parse(port_map->association_list(), anf);
    if(auto label = ctx->label())
        node->label = get_identifier(label->identifier());
    for(auto b : ctx->block_declarative_item()) {
        auto items = parse(b, anf);
        node->block_declarative_items.insert(node->block_declarative_items.end(), items.begin(), items.end());
    }
    for(auto c : ctx->concurrent_statement())
        node->concurrent_statements.emplace_back(parse(c, anf));
    return node;
}

ast::component_instantiation_statement* parse(vhdlParser::Component_instantiation_statementContext* ctx, ast::ast_node_factory& anf) {
    // component_instantiation_statement:
    //       instantiated_unit
    //           ( generic_map_aspect )?
    //           ( port_map_aspect )? SEMI
    // ;
    auto n = anf.create<ast::component_instantiation_statement>(ctx);
    auto unit = ctx->instantiated_unit();
    if(unit->KW_ENTITY()) {
        n->unit_kind = ast::instantiated_unit_kind_e::ENTITY;
        if(auto arch = unit->identifier()) {
            n->architecture_id = get_identifier(arch);
        }
    } else if(unit->KW_CONFIGURATION()) {
        n->unit_kind = ast::instantiated_unit_kind_e::CONFIGURATION;
    } else {
        n->unit_kind = ast::instantiated_unit_kind_e::COMPONENT;
    }
    n->unit_name = unit->selected_name() ? unit->selected_name()->getText() : get_optional_name(unit->name());
    if(auto generic_map = ctx->generic_map_aspect()) {
        n->generic_map = parse(generic_map->association_list(), anf);
    }
    if(auto port_map = ctx->port_map_aspect()) {
        n->port_map = parse(port_map->association_list(), anf);
    }
    return n;
}

ast::for_generate_statement* parse(vhdlParser::For_generate_statementContext* ctx, ast::ast_node_factory& anf) {
    // for_generate_statement:
    //     KW_FOR parameter_specification KW_GENERATE
    //         generate_statement_body
    //     KW_END KW_GENERATE ( label )? SEMI
    // ;
    auto n = anf.create<ast::for_generate_statement>(ctx);
    auto parameter = ctx->parameter_specification();
    n->parameter = get_identifier(parameter->identifier());
    n->range = parameter->discrete_range()->getText();
    parse(ctx->generate_statement_body(), n->body, anf);
    return n;
}

ast::if_generate_statement* parse(vhdlParser::If_generate_statementContext* ctx, ast::ast_node_factory& anf) {
    // if_generate_statement:
    //     KW_IF ( label COLON )? condition KW_GENERATE
    //         generate_statement_body
    //     ( KW_ELSIF ( label COLON )? condition KW_GENERATE
    //         generate_statement_body )*
    //     ( KW_ELSE ( label COLON )? KW_GENERATE
    //         generate_statement_body | {_input->LA(1) != KW_ELSE}? )
    //     KW_END KW_GENERATE ( label )? SEMI
    // ;
    auto n = anf.create<ast::if_generate_statement>(ctx);
    auto labels = ctx->label();
    auto conditions = ctx->condition();
    auto bodies = ctx->generate_statement_body();
    auto previous_token = static_cast<long long>(ctx->KW_IF()->getSymbol()->getTokenIndex());
    for(size_t i = 0; i < conditions.size(); ++i) {
        auto clause = anf.create<ast::if_generate_clause>(ctx);
        clause->condition = parse(conditions[i], anf);
        clause->label = find_label_between(labels, previous_token, conditions[i]->getStart()->getTokenIndex());
        if(i < bodies.size()) {
            parse(bodies[i], clause->body, anf);
            previous_token = bodies[i]->getStop()->getTokenIndex();
        } else {
            previous_token = conditions[i]->getStop()->getTokenIndex();
        }
        n->clauses.emplace_back(clause);
    }
    if(bodies.size() > conditions.size()) {
        n->has_else = true;
        auto else_token = ctx->KW_ELSE()->getSymbol()->getTokenIndex();
        auto else_body = bodies.back();
        n->else_label = find_label_between(labels, else_token, else_body->getStart()->getTokenIndex());
        parse(else_body, n->else_body, anf);
    }
    return n;
}

ast::case_generate_statement* parse(vhdlParser::Case_generate_statementContext* ctx, ast::ast_node_factory& anf) {
    // case_generate_statement:
    //     KW_CASE expression KW_GENERATE
    //         ( case_generate_alternative )+
    //     KW_END KW_GENERATE ( label )? SEMI
    // ;
    auto n = anf.create<ast::case_generate_statement>(ctx);
    n->expression = ctx->expression()->getText();
    for(auto alt : ctx->case_generate_alternative()) {
        auto parsed_alt = anf.create<ast::case_generate_alternative>(alt);
        parsed_alt->choices = parse(alt->choices(), anf);
        if(auto label = alt->label()) {
            parsed_alt->label = get_identifier(label->identifier());
        }
        parse(alt->generate_statement_body_with_begin_end(), parsed_alt->body, anf);
        n->alternatives.emplace_back(parsed_alt);
    }
    return n;
}

std::variant<ast::for_generate_statement*, ast::if_generate_statement*, ast::case_generate_statement*>
parse(vhdlParser::Generate_statementContext* ctx, ast::ast_node_factory& anf) {
    // generate_statement:
    //     for_generate_statement
    //     | if_generate_statement
    //     | case_generate_statement
    // ;
    if(auto s = ctx->for_generate_statement()) {
        return parse(s, anf);
    }
    if(auto s = ctx->if_generate_statement()) {
        return parse(s, anf);
    }
    if(auto s = ctx->case_generate_statement()) {
        return parse(s, anf);
    }
    throw std::runtime_error("Unsupported generate_statement alternative");
}

ast::target_item parse(vhdlParser::TargetContext* ctx, ast::ast_node_factory& anf) {
    // target:
    //       name
    //       | aggregate
    // ;
    if(auto aggregate = ctx->aggregate())
        return parse(aggregate, anf);
    return parse(ctx->name(), anf);
}

ast::force_mode_e parse(vhdlParser::Force_modeContext* ctx) {
    // force_mode: KW_IN | KW_OUT;
    if(!ctx)
        return ast::force_mode_e::DEFAULT;
    return ctx->KW_OUT() ? ast::force_mode_e::OUT : ast::force_mode_e::IN;
}

template <typename T> void parse_delay_mechanism(vhdlParser::Delay_mechanismContext* ctx, T* node, ast::ast_node_factory& anf) {
    if(!ctx)
        return;
    node->delay_mechanism_type = ctx->KW_INERTIAL() ? ast::delay_mechanism_e::INERTIAL : ast::delay_mechanism_e::TRANSPORT;
    if(ctx->KW_REJECT())
        node->delay_mechanism_reject = parse(ctx->expression(), anf);
}

std::vector<ast::conditional_expression_element*> parse(vhdlParser::Conditional_expressionsContext* ctx, ast::ast_node_factory& anf) {
    // conditional_expressions:
    //       expression KW_WHEN condition
    //       ( KW_ELSE expression KW_WHEN condition )*
    //       ( KW_ELSE expression | {_input->LA(1) != KW_ELSE}? )
    // ;
    const auto& expressions = ctx->expression();
    const auto& conditions = ctx->condition();

    std::vector<ast::conditional_expression_element*> elements;
    elements.reserve(expressions.size());

    const auto conditional_count = conditions.size();
    for(size_t i = 0; i < conditional_count; ++i) {
        auto element = anf.create<ast::conditional_expression_element>(ctx);
        element->value = parse(expressions[i], anf);
        element->condition = parse(conditions[i]->expression(), anf);
        elements.emplace_back(element);
    }

    if(expressions.size() > conditional_count) {
        auto element = anf.create<ast::conditional_expression_element>(ctx);
        element->value = parse(expressions[conditional_count], anf);
        elements.emplace_back(element);
    }

    return elements;
}

std::vector<ast::selected_expression_element*> parse(vhdlParser::Selected_expressionsContext* ctx, ast::ast_node_factory& anf) {
    // selected_expressions:
    //       expression KW_WHEN choices ( COMMA
    //       expression KW_WHEN choices )*
    // ;
    const auto& expressions = ctx->expression();
    const auto& choices = ctx->choices();

    std::vector<ast::selected_expression_element*> elements;
    elements.reserve(expressions.size());

    const auto count = std::min(expressions.size(), choices.size());
    for(size_t i = 0; i < count; ++i) {
        auto element = anf.create<ast::selected_expression_element>(ctx);
        element->waveform.value = parse(expressions[i], anf);
        element->choices = parse(choices[i], anf);
        elements.emplace_back(element);
    }

    return elements;
}

std::vector<ast::waveform_element> parse_waveform_values(vhdlParser::WaveformContext* ctx, ast::ast_node_factory& anf) {
    auto parsed = parse(ctx, anf);
    std::vector<ast::waveform_element> values;
    values.reserve(parsed.size());
    for(auto element : parsed)
        values.emplace_back(*element);
    return values;
}

std::vector<ast::conditional_waveform_element> parse_conditional_waveform_values(vhdlParser::Conditional_waveformsContext* ctx,
                                                                                 ast::ast_node_factory& anf) {
    auto parsed = parse(ctx, anf);
    std::vector<ast::conditional_waveform_element> values;
    values.reserve(parsed.size());
    for(auto element : parsed)
        values.emplace_back(*element);
    return values;
}

ast::sequential_statement_item parse(vhdlParser::Wait_statementContext* ctx, ast::ast_node_factory& anf) {
    // wait_statement:
    //        KW_WAIT ( sensitivity_clause )? ( condition_clause )? ( timeout_clause )? SEMI
    // ;
    auto node = anf.create<ast::wait_statement>(ctx);
    if(auto sensitivity = ctx->sensitivity_clause()) {
        const auto& names = sensitivity->sensitivity_list()->name();
        node->sensitivity_list.reserve(names.size());
        for(auto name : names)
            node->sensitivity_list.emplace_back(get_optional_name(name));
    }
    if(auto condition = ctx->condition_clause())
        node->condition_clause = parse(condition->condition()->expression(), anf);
    if(auto timeout = ctx->timeout_clause())
        node->timeout_clause = parse(timeout->expression(), anf);
    return node;
}

ast::sequential_statement_item parse(vhdlParser::Assertion_statementContext* ctx, ast::ast_node_factory& anf) {
    // assertion_statement: assertion SEMI;
    auto node = anf.create<ast::assertion_statement>(ctx);
    auto assertion = ctx->assertion();
    node->condition = parse(assertion->condition()->expression(), anf);
    const auto& expressions = assertion->expression();
    if(assertion->KW_REPORT() && !expressions.empty())
        node->report = parse(expressions[0], anf);
    if(assertion->KW_SEVERITY() && !expressions.empty())
        node->severity = parse(expressions[assertion->KW_REPORT() && expressions.size() > 1 ? 1 : 0], anf);
    return node;
}

ast::sequential_statement_item parse(vhdlParser::Report_statementContext* ctx, ast::ast_node_factory& anf) {
    // report_statement:
    //           KW_REPORT expression
    //               ( KW_SEVERITY expression )? SEMI
    // ;
    auto node = anf.create<ast::report_statement>(ctx);
    const auto& expressions = ctx->expression();
    node->report = parse(expressions[0], anf);
    if(ctx->KW_SEVERITY() && expressions.size() > 1)
        node->severity = parse(expressions[1], anf);
    return node;
}

ast::sequential_statement_item parse(vhdlParser::Simple_waveform_assignmentContext* ctx, ast::ast_node_factory& anf) {
    // simple_waveform_assignment:
    //       target CONASGN ( delay_mechanism )? waveform SEMI
    // ;
    auto node = anf.create<ast::simple_waveform_assignment>(ctx);
    node->target = parse(ctx->target(), anf);
    parse_delay_mechanism(ctx->delay_mechanism(), node, anf);
    node->waveform = parse_waveform_values(ctx->waveform(), anf);
    return node;
}

ast::sequential_statement_item parse(vhdlParser::Simple_force_assignmentContext* ctx, ast::ast_node_factory& anf) {
    // simple_force_assignment:
    //       target CONASGN KW_FORCE ( force_mode )? expression SEMI
    // ;
    auto node = anf.create<ast::simple_force_assignment>(ctx);
    node->target = parse(ctx->target(), anf);
    node->force_mode = parse(ctx->force_mode());
    auto element = ast::waveform_element{};
    element.value = parse(ctx->expression(), anf);
    node->waveform.emplace_back(element);
    return node;
}

ast::sequential_statement_item parse(vhdlParser::Simple_release_assignmentContext* ctx, ast::ast_node_factory& anf) {
    // simple_release_assignment:
    //       target CONASGN KW_RELEASE ( force_mode )? SEMI
    // ;
    auto node = anf.create<ast::simple_release_assignment>(ctx);
    node->target = parse(ctx->target(), anf);
    node->force_mode = parse(ctx->force_mode());
    return node;
}

ast::sequential_statement_item parse(vhdlParser::Conditional_waveform_assignmentContext* ctx, ast::ast_node_factory& anf) {
    // conditional_waveform_assignment:
    //       target CONASGN ( delay_mechanism )? conditional_waveforms SEMI
    // ;
    auto node = anf.create<ast::conditional_waveform_assignment>(ctx);
    node->target = parse(ctx->target(), anf);
    parse_delay_mechanism(ctx->delay_mechanism(), node, anf);
    node->conditional_waveforms = parse_conditional_waveform_values(ctx->conditional_waveforms(), anf);
    return node;
}

ast::sequential_statement_item parse(vhdlParser::Conditional_force_assignmentContext* ctx, ast::ast_node_factory& anf) {
    // conditional_force_assignment:
    //       target CONASGN KW_FORCE ( force_mode )? conditional_expressions SEMI
    // ;
    auto node = anf.create<ast::conditional_force_assignment>(ctx);
    node->target = parse(ctx->target(), anf);
    node->force_mode = parse(ctx->force_mode());
    node->conditional_expressions = parse(ctx->conditional_expressions(), anf);
    return node;
}

ast::sequential_statement_item parse(vhdlParser::Selected_waveform_assignmentContext* ctx, ast::ast_node_factory& anf) {
    // selected_waveform_assignment:
    //       KW_WITH expression KW_SELECT ( QUESTIONMARK )?
    //           target CONASGN ( delay_mechanism )? selected_waveforms SEMI
    // ;
    auto node = anf.create<ast::selected_waveform_assignment>(ctx);
    node->with_expression = parse(ctx->expression(), anf);
    node->is_questionable = ctx->QUESTIONMARK();
    node->target = parse(ctx->target(), anf);
    parse_delay_mechanism(ctx->delay_mechanism(), node, anf);
    node->selected_waveforms = parse(ctx->selected_waveforms(), anf);
    return node;
}

ast::sequential_statement_item parse(vhdlParser::Selected_force_assignmentContext* ctx, ast::ast_node_factory& anf) {
    // selected_force_assignment:
    //       KW_WITH expression KW_SELECT ( QUESTIONMARK )?
    //           target CONASGN KW_FORCE ( force_mode )? selected_expressions SEMI
    // ;
    auto node = anf.create<ast::selected_force_assignment>(ctx);
    node->with_expression = parse(ctx->expression(), anf);
    node->is_questionable = ctx->QUESTIONMARK();
    node->target = parse(ctx->target(), anf);
    node->force_mode = parse(ctx->force_mode());
    node->selected_expressions = parse(ctx->selected_expressions(), anf);
    return node;
}

ast::sequential_statement_item parse(vhdlParser::Signal_assignment_statementContext* ctx, ast::ast_node_factory& anf) {
    // signal_assignment_statement:
    //        simple_signal_assignment
    //       | conditional_signal_assignment
    //       | selected_signal_assignment
    // ;
    if(auto simple = ctx->simple_signal_assignment()) {
        if(auto s = simple->simple_waveform_assignment())
            return parse(s, anf);
        if(auto s = simple->simple_force_assignment())
            return parse(s, anf);
        if(auto s = simple->simple_release_assignment())
            return parse(s, anf);
    } else if(auto conditional = ctx->conditional_signal_assignment()) {
        if(auto s = conditional->conditional_waveform_assignment())
            return parse(s, anf);
        if(auto s = conditional->conditional_force_assignment())
            return parse(s, anf);
    } else if(auto selected = ctx->selected_signal_assignment()) {
        if(auto s = selected->selected_waveform_assignment())
            return parse(s, anf);
        if(auto s = selected->selected_force_assignment())
            return parse(s, anf);
    }
    throw std::runtime_error("Unsupported signal_assignment_statement alternative");
}

ast::sequential_statement_item parse(vhdlParser::Simple_variable_assignmentContext* ctx, ast::ast_node_factory& anf) {
    // simple_variable_assignment:
    //       target VARASGN expression SEMI
    // ;
    auto node = anf.create<ast::simple_variable_assignment>(ctx);
    node->target = parse(ctx->target(), anf);
    node->value = parse(ctx->expression(), anf);
    return node;
}

ast::sequential_statement_item parse(vhdlParser::Conditional_variable_assignmentContext* ctx, ast::ast_node_factory& anf) {
    // conditional_variable_assignment:
    //       target VARASGN conditional_expressions SEMI
    // ;
    auto node = anf.create<ast::conditional_variable_assignment>(ctx);
    node->target = parse(ctx->target(), anf);
    node->conditional_expressions = parse(ctx->conditional_expressions(), anf);
    return node;
}

ast::sequential_statement_item parse(vhdlParser::Selected_variable_assignmentContext* ctx, ast::ast_node_factory& anf) {
    // selected_variable_assignment:
    //       KW_WITH expression KW_SELECT ( QUESTIONMARK )?
    //           target VARASGN selected_expressions SEMI
    // ;
    auto node = anf.create<ast::selected_variable_assignment>(ctx);
    node->with_expression = parse(ctx->expression(), anf);
    node->is_questionable = ctx->QUESTIONMARK();
    node->target = parse(ctx->target(), anf);
    node->selected_expressions = parse(ctx->selected_expressions(), anf);
    return node;
}

ast::sequential_statement_item parse(vhdlParser::Variable_assignment_statementContext* ctx, ast::ast_node_factory& anf) {
    // variable_assignment_statement:
    //      simple_variable_assignment
    //      | conditional_variable_assignment
    //      | selected_variable_assignment
    // ;
    if(auto s = ctx->simple_variable_assignment())
        return parse(s, anf);
    if(auto s = ctx->conditional_variable_assignment())
        return parse(s, anf);
    if(auto s = ctx->selected_variable_assignment())
        return parse(s, anf);
    throw std::runtime_error("Unsupported variable_assignment_statement alternative");
}

ast::sequential_statement_item parse(vhdlParser::Procedure_call_statementContext* ctx, ast::ast_node_factory& anf) {
    // procedure_call_statement: procedure_call SEMI;
    auto node = anf.create<ast::procedure_call_statement>(ctx);
    node->name = get_optional_name(ctx->procedure_call()->name());
    return node;
}

ast::sequential_statement_item parse(vhdlParser::If_statementContext* ctx, ast::ast_node_factory& anf) {
    // if_statement:
    //           KW_IF condition KW_THEN
    //               sequence_of_statements
    //           ( KW_ELSIF condition KW_THEN
    //               sequence_of_statements )*
    //           ( KW_ELSE sequence_of_statements | | {_input->LA(1) != KW_ELSE}? )
    //           KW_END KW_IF ( label )? SEMI
    // ;
    auto node = anf.create<ast::if_statement>(ctx);
    const auto& conditions = ctx->condition();
    const auto& statement_blocks = ctx->sequence_of_statements();
    node->if_clauses.reserve(conditions.size());
    for(size_t i = 0; i < conditions.size(); ++i)
        node->if_clauses.emplace_back(parse(conditions[i]->expression(), anf), parse(statement_blocks[i], anf));
    if(ctx->KW_ELSE() && statement_blocks.size() > conditions.size())
        node->else_clauses = parse(statement_blocks[conditions.size()], anf);
    return node;
}

ast::sequential_statement_item parse(vhdlParser::Case_statementContext* ctx, ast::ast_node_factory& anf) {
    // case_statement:
    //           KW_CASE ( QUESTIONMARK )? expression KW_IS
    //               case_statement_alternative+
    //           KW_END KW_CASE ( QUESTIONMARK )? ( label )? SEMI
    // ;
    auto node = anf.create<ast::case_statement>(ctx);
    node->is_matching = !ctx->QUESTIONMARK().empty();
    node->expression = parse(ctx->expression(), anf);
    const auto& alternatives = ctx->case_statement_alternative();
    node->alternatives.reserve(alternatives.size());
    for(auto alternative : alternatives) {
        ast::case_statement_alternative parsed;
        parsed.choices = parse(alternative->choices(), anf);
        parsed.statements = parse(alternative->sequence_of_statements(), anf);
        node->alternatives.emplace_back(std::move(parsed));
    }
    return node;
}

ast::parameter_specification* parse(vhdlParser::Parameter_specificationContext* ctx, ast::ast_node_factory& anf) {
    // parameter_specification:
    //       identifier KW_IN discrete_range
    // ;
    auto node = anf.create<ast::parameter_specification>(ctx);
    node->for_identifier = get_identifier(ctx->identifier());
    node->range = parse(ctx->discrete_range(), anf);
    return node;
}

ast::sequential_statement_item parse(vhdlParser::Loop_statementContext* ctx, ast::ast_node_factory& anf) {
    // loop_statement:
    //           ( iteration_scheme )? KW_LOOP
    //               sequence_of_statements
    //           KW_END KW_LOOP ( label )? SEMI
    // ;
    auto node = anf.create<ast::loop_statement>(ctx);
    if(auto iteration = ctx->iteration_scheme()) {
        if(auto condition = iteration->condition())
            std::visit([node](auto expr) { node->iteration_scheme = expr; }, parse(condition->expression(), anf));
        else if(auto parameter = iteration->parameter_specification())
            node->iteration_scheme = parse(parameter, anf);
    }
    node->statements = parse(ctx->sequence_of_statements(), anf);
    return node;
}

ast::sequential_statement_item parse(vhdlParser::Next_statementContext* ctx, ast::ast_node_factory& anf) {
    // next_statement:
    //       KW_NEXT ( label )? ( KW_WHEN condition )? SEMI
    // ;
    auto node = anf.create<ast::next_statement>(ctx);
    if(auto label = ctx->label())
        node->label = get_identifier(label->identifier());
    if(auto condition = ctx->condition())
        node->exit_expression = parse(condition->expression(), anf);
    return node;
}

ast::sequential_statement_item parse(vhdlParser::Exit_statementContext* ctx, ast::ast_node_factory& anf) {
    // exit_statement:
    //       KW_EXIT ( label )? ( KW_WHEN condition )? SEMI
    // ;
    auto node = anf.create<ast::exit_statement>(ctx);
    if(auto label = ctx->label())
        node->label = get_identifier(label->identifier());
    if(auto condition = ctx->condition())
        node->exit_expression = parse(condition->expression(), anf);
    return node;
}

ast::sequential_statement_item parse(vhdlParser::Return_statementContext* ctx, ast::ast_node_factory& anf) {
    // return_statement:
    //       KW_RETURN ( expression )? SEMI
    // ;
    auto node = anf.create<ast::return_statement>(ctx);
    if(auto expression = ctx->expression())
        node->return_expression = parse(expression, anf);
    return node;
}

ast::sequential_statement_item parse(vhdlParser::Null_statementContext* ctx, ast::ast_node_factory& anf) {
    // null_statement:
    //       KW_NULL SEMI
    // ;
    return anf.create<ast::null_statement>(ctx);
}

ast::sequential_statement_item parse_statement(vhdlParser::Sequential_statementContext* ctx, ast::ast_node_factory& anf) {
    if(auto s = ctx->wait_statement())
        return parse(s, anf);
    if(auto s = ctx->assertion_statement())
        return parse(s, anf);
    if(auto s = ctx->report_statement())
        return parse(s, anf);
    if(auto s = ctx->signal_assignment_statement())
        return parse(s, anf);
    if(auto s = ctx->variable_assignment_statement())
        return parse(s, anf);
    if(auto s = ctx->procedure_call_statement())
        return parse(s, anf);
    if(auto s = ctx->if_statement())
        return parse(s, anf);
    if(auto s = ctx->case_statement())
        return parse(s, anf);
    if(auto s = ctx->loop_statement())
        return parse(s, anf);
    if(auto s = ctx->next_statement())
        return parse(s, anf);
    if(auto s = ctx->exit_statement())
        return parse(s, anf);
    if(auto s = ctx->return_statement())
        return parse(s, anf);
    if(auto s = ctx->null_statement())
        return parse(s, anf);
    throw std::runtime_error("Unsupported sequential_statement alternative");
}

ast::sequential_statement* parse(vhdlParser::Sequential_statementContext* ctx, ast::ast_node_factory& anf) {
    // sequential_statement:
    //       ( label COLON )?
    //       ( wait_statement
    //         | assertion_statement
    //         | report_statement
    //         | signal_assignment_statement
    //         | variable_assignment_statement
    //         | procedure_call_statement
    //         | if_statement
    //         | case_statement
    //         | loop_statement
    //         | next_statement
    //         | exit_statement
    //         | return_statement
    //         | null_statement
    //       )
    // ;
    auto node = anf.create<ast::sequential_statement>(ctx);
    if(auto label = ctx->label())
        node->label = get_identifier(label->identifier());
    node->stmt = parse_statement(ctx, anf);
    return node;
}

std::vector<ast::sequential_statement_item> parse(vhdlParser::Sequence_of_statementsContext* ctx, ast::ast_node_factory& anf) {
    // sequence_of_statements:
    //       ( sequential_statement )*
    // ;
    const auto& statements = ctx->sequential_statement();
    std::vector<ast::sequential_statement_item> parsed;
    parsed.reserve(statements.size());
    for(auto statement : statements)
        parsed.emplace_back(parse_statement(statement, anf));
    return parsed;
}

ast::process_statement* parse(vhdlParser::Process_statementContext* ctx, ast::ast_node_factory& anf) {
    // process_statement:
    //           ( KW_POSTPONED )? KW_PROCESS ( LPAREN process_sensitivity_list RPAREN )? ( KW_IS )?
    //               ( process_declarative_item )*
    //           KW_BEGIN
    //               ( sequential_statement )*
    //           KW_END ( KW_POSTPONED )? KW_PROCESS ( label )? SEMI
    // ;
    auto n = anf.create<ast::process_statement>(ctx);
    n->postponed = !ctx->KW_POSTPONED().empty();
    if(auto sensitivity = ctx->process_sensitivity_list()) {
        if(sensitivity->KW_ALL()) {
            n->sensitivity_all = true;
        } else if(auto list = sensitivity->sensitivity_list()) {
            for(auto name : list->name()) {
                n->sensitivity_list.emplace_back(get_optional_name(name));
            }
        }
    }
    auto declarative_items = ctx->process_declarative_item();
    n->declarative_items.reserve(declarative_items.size());
    for(auto d : declarative_items) {
        auto items = parse(d, anf);
        n->declarative_items.insert(n->declarative_items.end(), items.begin(), items.end());
    }
    for(auto s : ctx->sequential_statement()) {
        n->sequential_statements.emplace_back(parse(s, anf));
    }
    return n;
}

ast::concurrent_procedure_call_statement* parse(vhdlParser::Concurrent_procedure_call_statementContext* ctx, ast::ast_node_factory& anf) {
    // concurrent_procedure_call_statement:
    //       ( KW_POSTPONED )? procedure_call_statement
    // ;
    auto n = anf.create<ast::concurrent_procedure_call_statement>(ctx);
    n->postponed = ctx->KW_POSTPONED();
    n->name = get_optional_name(ctx->procedure_call_statement()->procedure_call()->name());
    return n;
}

ast::concurrent_assertion_statement* parse(vhdlParser::Concurrent_assertion_statementContext* ctx, ast::ast_node_factory& anf) {
    // concurrent_assertion_statement:
    //       ( KW_POSTPONED )? assertion_statement
    // ;
    auto n = anf.create<ast::concurrent_assertion_statement>(ctx);
    n->postponed = ctx->KW_POSTPONED();
    auto assertion = ctx->assertion_statement()->assertion();
    n->condition = parse(assertion->condition()->expression(), anf);
    auto expressions = assertion->expression();
    if(assertion->KW_REPORT() && !expressions.empty()) {
        n->report = parse(expressions[0], anf);
    }
    if(assertion->KW_SEVERITY() && !expressions.empty()) {
        n->severity = parse(expressions[assertion->KW_REPORT() && expressions.size() > 1 ? 1 : 0], anf);
    }
    return n;
}

std::vector<ast::waveform_element*> parse(vhdlParser::WaveformContext* ctx, ast::ast_node_factory& anf) {
    // waveform:
    //       waveform_element ( COMMA waveform_element )*
    //       | KW_UNAFFECTED
    // ;
    std::vector<ast::waveform_element*> elements;
    const auto& waveform_elements = ctx->waveform_element();
    elements.reserve(waveform_elements.size());
    for(auto waveform_element_ctx : waveform_elements) {
        auto element = anf.create<ast::waveform_element>(waveform_element_ctx);
        if(auto value = waveform_element_ctx->expression(0))
            element->value = parse(value, anf);
        if(auto after = waveform_element_ctx->expression(1))
            element->after_expression = parse(after, anf);
        elements.emplace_back(element);
    }
    return elements;
}

std::vector<ast::conditional_waveform_element*> parse(vhdlParser::Conditional_waveformsContext* ctx, ast::ast_node_factory& anf) {
    // conditional_waveforms:
    //       waveform KW_WHEN condition
    //       ( KW_ELSE waveform KW_WHEN condition )*
    //       ( KW_ELSE waveform | {_input->LA(1) != KW_ELSE}? )
    // ;
    const auto& waveforms = ctx->waveform();
    const auto& conditions = ctx->condition();

    std::vector<ast::conditional_waveform_element*> elements;
    elements.reserve(waveforms.size());

    const auto conditional_count = conditions.size();
    for(size_t i = 0; i < conditional_count; ++i) {
        auto element = anf.create<ast::conditional_waveform_element>(ctx);
        element->waveform = parse(waveforms[i], anf);
        element->condition = parse(conditions[i]->expression(), anf);
        elements.emplace_back(element);
    }

    if(waveforms.size() > conditional_count) {
        auto element = anf.create<ast::conditional_waveform_element>(ctx);
        element->waveform = parse(waveforms[conditional_count], anf);
        elements.emplace_back(element);
    }

    return elements;
}

std::vector<ast::selected_waveform_element*> parse(vhdlParser::Selected_waveformsContext* ctx, ast::ast_node_factory& anf) {
    // selected_waveforms:
    //       waveform KW_WHEN choices (COMMA waveform KW_WHEN choices)*
    // ;
    const auto& waveforms = ctx->waveform();
    const auto& choices = ctx->choices();

    std::vector<ast::selected_waveform_element*> elements;
    elements.reserve(waveforms.size());

    const auto count = std::min(waveforms.size(), choices.size());
    for(size_t i = 0; i < count; ++i) {
        auto element = anf.create<ast::selected_waveform_element>(ctx);
        element->waveform = parse(waveforms[i], anf);

        auto parsed_choices = parse(choices[i], anf);
        element->choices.reserve(parsed_choices.size());
        for(auto choice : parsed_choices)
            element->choices.emplace_back(choice);

        elements.emplace_back(element);
    }

    return elements;
}

ast::concurrent_signal_assignment_any* parse(vhdlParser::Concurrent_signal_assignment_anyContext* ctx, ast::ast_node_factory& anf) {
    // concurrent_signal_assignment_any:
    //       target CONASGN ( KW_GUARDED )? ( delay_mechanism )?
    //        ( waveform | conditional_waveforms ) SEMI
    // ;
    auto n = anf.create<ast::concurrent_signal_assignment_any>(ctx);
    // n->postponed = ctx->KW_POSTPONED();
    n->target = parse(ctx->target(), anf);
    n->guarded = ctx->KW_GUARDED();
    if(auto dm = ctx->delay_mechanism()) {
        n->delay_mechanism_type = dm->KW_INERTIAL() ? ast::delay_mechanism_e::INERTIAL : ast::delay_mechanism_e::TRANSPORT;
        if(dm->KW_REJECT())
            n->delay_mechanism_reject = parse(ctx->delay_mechanism()->expression(), anf);
    }
    if(auto waveform = ctx->waveform()) {
        n->kind = ast::concurrent_signal_assignment_kind_e::SIMPLE;
        n->waveform = parse(waveform, anf);
    } else if(auto conditional = ctx->conditional_waveforms()) {
        n->kind = ast::concurrent_signal_assignment_kind_e::CONDITIONAL;
        n->conditional_waveforms = parse(conditional, anf);
    }
    return n;
}

ast::concurrent_selected_signal_assignment* parse(vhdlParser::Concurrent_selected_signal_assignmentContext* ctx,
                                                  ast::ast_node_factory& anf) {
    // concurrent_selected_signal_assignment:
    //       KW_WITH expression KW_SELECT ( QUESTIONMARK )?
    //           target CONASGN ( KW_GUARDED )? ( delay_mechanism )? selected_waveforms SEMI
    // ;
    auto n = anf.create<ast::concurrent_selected_signal_assignment>(ctx);
    n->is_questionable = ctx->QUESTIONMARK() != nullptr;
    // n->postponed = ctx->KW_POSTPONED();
    n->with_expression = parse(ctx->expression(), anf);
    n->target = parse(ctx->target(), anf);
    n->guarded = ctx->KW_GUARDED();
    if(auto delay_mechanism = ctx->delay_mechanism()) {
        n->delay_mechanism_type = delay_mechanism->KW_INERTIAL() ? ast::delay_mechanism_e::INERTIAL : ast::delay_mechanism_e::TRANSPORT;
        if(delay_mechanism->KW_REJECT())
            n->delay_mechanism_reject = parse(delay_mechanism->expression(), anf);
    }
    if(auto selected_waveforms = ctx->selected_waveforms())
        n->selected_waveforms = parse(selected_waveforms, anf);
    return n;
}

ast::concurrent_statement* parse(vhdlParser::Concurrent_statement_with_optional_labelContext* ctx, ast::ast_node_factory& anf) {
    // concurrent_statement_with_optional_label:
    //       process_statement
    //       | concurrent_procedure_call_statement
    //       | concurrent_assertion_statement
    //       | concurrent_signal_assignment_statement
    // ;
    auto stmt = anf.create<ast::concurrent_statement>(ctx);
    if(auto s = ctx->process_statement()) {
        stmt->statement = parse(s, anf);
    }
    if(auto s = ctx->concurrent_procedure_call_statement()) {
        stmt->statement = parse(s, anf);
    }
    if(auto s = ctx->concurrent_assertion_statement()) {
        stmt->statement = parse(s, anf);
    }
    if(auto s = ctx->concurrent_signal_assignment_statement()) {
        if(auto any = s->concurrent_signal_assignment_any()) {
            auto n = parse(any, anf);
            n->postponed = s->KW_POSTPONED();
            stmt->statement = n;
        } else if(auto selected = s->concurrent_selected_signal_assignment()) {
            auto n = parse(selected, anf);
            n->postponed = s->KW_POSTPONED();
            stmt->statement = n;
        }
    }
    return stmt;
}

ast::concurrent_statement* parse(vhdlParser::Concurrent_statementContext* ctx, ast::ast_node_factory& anf) {
    // concurrent_statement:
    //       label COLON (block_statement
    //                    | component_instantiation_statement
    //                    | generate_statement
    //                    | concurrent_statement_with_optional_label)
    //       | concurrent_statement_with_optional_label
    // ;
    ast::concurrent_statement* n = anf.create<ast::concurrent_statement>(ctx);
    if(auto label = ctx->label()) {
        n->label = get_identifier(label->identifier());
    }
    if(auto s = ctx->block_statement()) {
        n->statement = parse(s, anf);
    } else if(auto s = ctx->component_instantiation_statement()) {
        n->statement = parse(s, anf);
    } else if(auto s = ctx->generate_statement()) {
        std::visit([n](auto stmt) { n->statement = stmt; }, parse(s, anf));
    } else if(auto s = ctx->concurrent_statement_with_optional_label()) {
        n->statement = parse(s, anf)->statement;
    }
    return n;
}

ast::architecture_body* parse(vhdlParser::Architecture_bodyContext* ctx, ast::ast_node_factory& anf) {
    // architecture_body:
    //       KW_ARCHITECTURE identifier KW_OF name KW_IS
    //           ( block_declarative_item )*
    //       KW_BEGIN
    //           ( concurrent_statement )*
    //       KW_END ( KW_ARCHITECTURE )? ( identifier )? SEMI
    // ;
    auto n = anf.create<ast::architecture_body>(ctx);
    n->identifier = ctx->identifier(0)->getText();
    n->primary = parse(ctx->name(), anf);
    for(auto b : ctx->block_declarative_item()) {
        auto items = parse(b, anf);
        n->block_declarative_items.insert(n->block_declarative_items.end(), items.begin(), items.end());
    }
    for(auto c : ctx->concurrent_statement()) {
        n->concurrent_statements.emplace_back(parse(c, anf));
    }
    return n;
}

ast::subprogram_body* parse(vhdlParser::Subprogram_bodyContext* ctx, ast::ast_node_factory& anf) {
    // subprogram_body:
    //       subprogram_specification KW_IS
    //           ( process_declarative_item )*
    //       KW_BEGIN
    //           ( sequential_statement )*
    //       KW_END ( subprogram_kind )? ( designator )? SEMI
    // ;
    auto node = anf.create<ast::subprogram_body>(ctx);
    node->specification = parse(ctx->subprogram_specification(), anf);
    for(auto item : ctx->process_declarative_item()) {
        for(auto parsed : parse(item, anf))
            std::visit([node](auto value) { node->declarative_items.emplace_back(value); }, parsed);
    }
    for(auto stmt : ctx->sequential_statement())
        node->sequential_statements.emplace_back(parse(stmt, anf));
    return node;
}

ast::package_body* parse(vhdlParser::Package_bodyContext* ctx, ast::ast_node_factory& anf) {
    // package_body:
    //       KW_PACKAGE KW_BODY identifier KW_IS
    //           ( process_declarative_item )*
    //       KW_END ( KW_PACKAGE KW_BODY )? ( identifier )? SEMI
    // ;
    auto node = anf.create<ast::package_body>(ctx);
    node->identifier = get_identifier(ctx->identifier(0));
    for(auto item : ctx->process_declarative_item()) {
        for(auto parsed : parse(item, anf))
            node->declarative_items.emplace_back(parsed);
    }
    return node;
}

ast::constraint_item parse(vhdlParser::ConstraintContext* ctx, ast::ast_node_factory& anf) {
    // constraint:
    //       range_constraint
    //       | element_constraint
    // ;
    if(auto range_constraint = ctx->range_constraint()) {
        auto range = range_constraint->range();
        if(auto attribute = range->attribute_name())
            return parse(attribute, anf);
        if(auto explicit_range = range->explicit_range())
            return parse(explicit_range, anf);
    } else if(auto element_constraint = ctx->element_constraint()) {
        return parse(element_constraint, anf);
    }

    throw std::runtime_error("Unsupported constraint");
}

std::vector<ast::signal_declaration*> parse(vhdl_antlr::vhdlParser::Signal_declarationContext* ctx, ast::ast_node_factory& anf) {
    // signal_declaration:
    //       KW_SIGNAL identifier_list COLON subtype_indication ( signal_kind )? ( VARASGN expression )? SEMI
    // ;
    std::vector<ast::signal_declaration*> res;
    for(auto name : ctx->identifier_list()->identifier()) {
        auto node = anf.create<ast::signal_declaration>(ctx);
        node->identifier = get_identifier(name);
        auto subtype = ctx->subtype_indication();
        if(auto resolution = subtype->resolution_indication())
            node->resolution = parse(resolution, anf);
        node->type = parse(subtype->type_mark(), anf);
        if(auto constraint = subtype->constraint())
            node->constraint = parse(constraint, anf);
        node->is_bus = ctx->signal_kind() && ctx->signal_kind()->KW_BUS();
        node->is_register = ctx->signal_kind() && ctx->signal_kind()->KW_REGISTER();
        if(ctx->expression())
            node->expression = parse(ctx->expression(), anf);
        node->mode = ast::signal_mode_e::NONE;
        res.push_back(node);
    }
    return res;
}

} // namespace context
} // namespace parser
