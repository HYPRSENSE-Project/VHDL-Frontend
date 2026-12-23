#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Check actual successful parse paths against the reviewed outer-alternative ledger.

The ledger is deliberately an outer-alternative inventory. It does not claim
coverage of every nested EBNF decision, nor of semantic restrictions from prose.
"""
import argparse
import json
import os
from pathlib import Path
import re
import subprocess

ROOT = Path(__file__).resolve().parents[1]
LEDGER = ROOT / 'tests/parser_2008_grammar_coverage.json'


# Clause anchors refer to the normative definitions. Annex C is only the index.
CLAUSE_GROUPS = {
    '8.1': 'name name_literal suffix',
    '8.3': 'selected_name',
    '8.5': 'name_slice_part',
    '8.6': 'name_attribute_part attribute_name attribute_designator',
    '3.2': 'entity_declaration entity_declarative_item entity_statement',
    '3.3': 'architecture_body block_declarative_item',
    '3.4': 'configuration_declaration configuration_declarative_item block_configuration block_specification generate_specification configuration_item component_configuration',
    '4.2': 'subprogram_declaration subprogram_specification procedure_specification function_specification subprogram_header designator operator_symbol formal_parameter_list',
    '4.3': 'subprogram_body subprogram_kind',
    '4.4': 'subprogram_instantiation_declaration',
    '4.5.3': 'signature',
    '4.7': 'package_declaration package_declarative_item',
    '4.8': 'package_body',
    '4.9': 'package_instantiation_declaration',
    '5.2': 'explicit_range scalar_type_definition range_constraint range direction enumeration_type_definition enumeration_literal integer_type_definition physical_type_definition primary_unit_declaration secondary_unit_declaration floating_type_definition',
    '5.3': 'composite_type_definition array_type_definition unbounded_array_definition constrained_array_definition index_subtype_definition array_constraint array_element_constraint index_constraint discrete_range discrete_subtype_indication record_type_definition element_declaration element_subtype_definition record_constraint record_element_constraint',
    '5.4': 'access_type_definition',
    '5.5': 'file_type_definition',
    '5.6': 'protected_type_definition protected_type_declaration protected_type_declarative_item protected_type_body',
    '6.2': 'type_declaration full_type_declaration type_definition incomplete_type_declaration',
    '6.3': 'subtype_declaration subtype_indication resolution_indication element_resolution array_element_resolution record_resolution record_element_resolution type_mark constraint element_constraint',
    '6.4': 'object_declaration constant_declaration signal_declaration signal_kind variable_declaration file_declaration file_open_information file_logical_name identifier_list',
    '6.5': 'interface_declaration interface_object_declaration interface_constant_declaration interface_signal_declaration interface_variable_declaration interface_file_declaration signal_mode interface_type_declaration interface_incomplete_type_declaration interface_subprogram_declaration interface_subprogram_specification interface_procedure_specification interface_function_specification interface_subprogram_default interface_package_declaration interface_package_generic_map_aspect interface_list interface_element generic_clause generic_list port_clause port_list association_list association_element formal_part actual_part actual_designator generic_map_aspect port_map_aspect',
    '6.6': 'alias_declaration alias_designator',
    '6.7': 'attribute_declaration',
    '6.8': 'component_declaration',
    '6.9': 'group_template_declaration entity_class_entry_list entity_class_entry',
    '6.10': 'group_declaration group_constituent_list group_constituent',
    '7.2': 'attribute_specification entity_specification entity_class entity_name_list entity_designator entity_tag',
    '7.3': 'configuration_specification simple_configuration_specification compound_configuration_specification component_specification instantiation_list binding_indication entity_aspect unit_ref verification_unit_binding_indication verification_unit_list',
    '7.4': 'disconnection_specification guarded_signal_specification signal_list',
    '8.7': 'external_name external_pathname package_pathname absolute_pathname relative_pathname partial_pathname pathname_element',
    '9.1': 'expression relation shift_expression simple_expression term factor primary',
    '9.2': 'logical_operator relational_operator shift_operator adding_operator sign multiplying_operator miscellaneous_operator',
    '9.3': 'numeric_literal physical_literal aggregate element_association choices choice qualified_expression allocator',
    '10.1': 'sequence_of_statements sequential_statement',
    '10.2': 'wait_statement sensitivity_clause sensitivity_list condition_clause condition timeout_clause',
    '10.3': 'assertion_statement assertion',
    '10.4': 'report_statement',
    '10.5': 'signal_assignment_statement simple_signal_assignment simple_waveform_assignment simple_force_assignment simple_release_assignment force_mode delay_mechanism target waveform waveform_element conditional_signal_assignment conditional_waveform_assignment conditional_waveforms conditional_force_assignment conditional_expressions selected_signal_assignment selected_waveform_assignment selected_waveforms selected_force_assignment selected_expressions',
    '10.6': 'variable_assignment_statement simple_variable_assignment conditional_variable_assignment selected_variable_assignment',
    '10.7': 'procedure_call_statement procedure_call',
    '10.8': 'if_statement',
    '10.9': 'case_statement case_statement_alternative',
    '10.10': 'loop_statement iteration_scheme parameter_specification',
    '10.11': 'next_statement',
    '10.12': 'exit_statement',
    '10.13': 'return_statement',
    '10.14': 'null_statement',
    '11.1': 'concurrent_statement_with_optional_label concurrent_statement label',
    '11.2': 'block_statement block_header',
    '11.3': 'process_statement process_sensitivity_list process_or_package_declarative_item process_declarative_item',
    '11.4': 'concurrent_procedure_call_statement',
    '11.5': 'concurrent_assertion_statement',
    '11.6': 'concurrent_signal_assignment_statement concurrent_signal_assignment_any concurrent_selected_signal_assignment',
    '11.7': 'component_instantiation_statement instantiated_unit',
    '11.8': 'generate_statement for_generate_statement if_generate_statement case_generate_statement case_generate_alternative generate_statement_body_with_begin_end generate_statement_body',
    '12.4': 'use_clause',
    '13': 'design_file design_unit library_unit primary_unit secondary_unit library_clause logical_name_list context_declaration context_clause context_item context_reference',
    '15.4': 'identifier',
}
CLAUSES = {rule: clause for clause, rules in CLAUSE_GROUPS.items() for rule in rules.split()}


def inventory():
    source = (ROOT / 'src/grammar/vhdlParser.g4').read_text(encoding='utf-8')
    source = re.sub(r'//[^\n]*|/\*.*?\*/', '', source, flags=re.S)
    tokens = re.findall(r'\{[^{}]*\}\??|[A-Za-z_]\w*|[():;|?*+]', source)
    result = {}
    index = 0
    while index + 1 < len(tokens):
        rule = tokens[index]
        if not re.fullmatch(r'[a-z]\w*', rule) or tokens[index + 1] != ':':
            index += 1
            continue
        index += 2
        depth, alternatives, current = 0, [], []
        while tokens[index] != ';':
            token = tokens[index]
            if token == '|' and depth == 0:
                alternatives.append(current)
                current = []
            else:
                current.append('{predicate}?' if token.startswith('{') else token)
                depth += (token == '(') - (token == ')')
            index += 1
        alternatives.append(current)
        for number, body in enumerate(alternatives, 1):
            result[f'{rule}#{number}'] = ' '.join(body)
        index += 1
    return result


def token_alternatives():
    groups = {}
    for key, syntax in inventory().items():
        groups.setdefault(key.split('#')[0], []).append((key, syntax))
    return [(rule, syntax, int(key.split('#')[1]))
            for rule, rows in groups.items()
            if len(rows) > 1 and all(re.fullmatch(r'[A-Z][A-Z_0-9]*', syntax) for _, syntax in rows)
            for key, syntax in rows]


def read_hits(path):
    hits = {}
    for line in path.read_text(encoding='utf-8').splitlines():
        alternative, case = line.split('\t')
        hits.setdefault(alternative, set()).add(case)
    return hits


def validate_inventory():
    rows = json.loads(LEDGER.read_text(encoding='utf-8'))['alternatives']
    indexed = {r['id']: r for r in rows}
    expected = inventory()
    if len(indexed) != len(rows) or set(indexed) != set(expected):
        raise ValueError('Grammar alternative inventory changed; review and update the ledger.')
    for key, row in indexed.items():
        if row['syntax'] != expected[key] or row['clauses'] != [CLAUSES[key.split('#')[0]]] or not row['owner']:
            raise ValueError('Stale syntax or missing traceability: ' + key)
        if row['status'] == 'covered':
            if not row['cases']:
                raise ValueError('Covered alternative requires evidence: ' + key)
        elif row['status'] in {'gap', 'deferred-M3'}:
            if not row.get('issue') or not row.get('reason') or row['cases']:
                raise ValueError('A gap requires a stable issue, reason and no claimed test evidence: ' + key)
        else:
            raise ValueError('Unknown coverage status: ' + key)
    return indexed


def write_ledger(hits):
    # This explicit authoring operation proposes grammar evidence, never LRM
    # conformance or static legality. The resulting gaps require human review.
    rows = []
    for key, syntax in inventory().items():
        rule = key.split('#')[0]
        row = dict(id=key, syntax=syntax, clauses=[CLAUSES[rule]],
                   owner='parser', status='covered' if hits.get(key) else 'gap', cases=sorted(hits.get(key, []))[:3])
        if not row['cases']:
            row.update(issue='M2-COV-' + key.replace('#', '-'),
                       reason='No successful catalog fixture currently exercises this outer alternative; remain open until a focused fixture and AST oracle are added.')
            if (rule.startswith('verification_unit') or 'verification_unit_binding' in syntax or
                    rule == 'compound_configuration_specification' or syntax == 'compound_configuration_specification' or
                    (rule == 'entity_class' and syntax in {'KW_PROPERTY', 'KW_SEQUENCE'})):
                row.update(status='deferred-M3', reason='PSL verification-unit binding is part of M3; syntax recognition alone would not establish preservation or PSL support.')
            elif rule == 'floating_type_definition' or (rule == 'scalar_type_definition' and syntax == 'floating_type_definition'):
                row['reason'] = 'Integer and floating type productions share identical range syntax in this grammar. Numeric type semantics depend on bound types; real-bound cases exercise the shared numeric representation, not this unreachable alternative.'
            elif rule in {'object_declaration', 'miscellaneous_operator'}:
                row['reason'] = 'Unreferenced grammar helper: its alternatives are inlined at reachable declaration/operator sites. This row is retained rather than counted as executed.'
            elif rule == 'waveform_element' and syntax.startswith('KW_NULL'):
                row['reason'] = 'The earlier expression alternative also accepts the null primary. Null waveforms (including delayed null) are tested through that path and preserved as literal nodes; this redundant path is not observed.'
            elif rule == 'actual_part' and syntax.startswith('name LPAREN'):
                row['reason'] = 'Call/conversion syntax is also accepted by actual_designator -> expression -> name. The AST retains call operands there; choosing the conversion denotation is a later semantic obligation.'
            elif rule == 'generate_specification' and syntax == 'label':
                row['reason'] = 'A bare identifier also matches the earlier discrete-subtype alternative; syntax retains the identifier but generate-label versus discrete-type interpretation requires semantic resolution.'
        rows.append(row)
    data = dict(scope='Repository parser outer alternatives, reconciled with LRM-family cases. Nested EBNF branches and prose legality are separately recorded gaps, not covered by this metric.', alternatives=rows, limitations=[dict(issue='M2-COV-NESTED', owner='parser', reason='Outer alternative coverage does not measure each nested EBNF choice or repetition boundary. The syntax field inventories those branches; family fixtures and AST assertions provide focused evidence, with full automatic nested-decision accounting still open.'), dict(issue='M2-COV-LRM', owner='parser', reason='This inventory checks every current grammar alternative. Exhaustive comparison to all LRM prose restrictions and omitted or merged productions remains a separate conformance audit; missing PSL/directive constructs are tracked under M3.')])
    LEDGER.write_text(json.dumps(data, indent=2) + '\n', encoding='utf-8')


def check_hits(hits):
    rows = validate_inventory()
    cases = {c['id']: c for c in json.loads((ROOT / 'tests/parser_2008_cases.json').read_text())}
    if not set(hits) <= set(rows):
        raise ValueError('Unexpected recorded alternatives: ' + str(set(hits) - set(rows)))
    for key, ids in hits.items():
        for case in ids:
            if case not in cases or cases[case]['expect']['G'] != 'accept':
                raise ValueError('Coverage must come from an accepted catalog case: ' + case)
    for key, row in rows.items():
        if row['status'] == 'covered' and not set(row['cases']) <= hits.get(key, set()):
            raise ValueError('Recorded witness no longer exercises ' + key)
        if row['status'] != 'covered' and hits.get(key):
            raise ValueError('Previously open gap is now exercised; review and promote ' + key)
    print(f"Grammar: {sum(r['status'] == 'covered' for r in rows.values())}/{len(rows)} outer alternatives exercised; all other alternatives have explicit gaps.")


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--runner', type=Path)
    p.add_argument('--report', type=Path)
    p.add_argument('--write-ledger', action='store_true')
    args = p.parse_args()
    if args.runner:
        if args.report is None:
            p.error('--runner requires --report')
        args.report.parent.mkdir(parents=True, exist_ok=True)
        if args.report.exists():
            args.report.unlink()
        env = dict(os.environ, PARSER_2008_COVERAGE_OUTPUT=str(args.report.resolve()))
        subprocess.run([str(args.runner.resolve()), '[coverage-driver]', '--reporter', 'compact'], env=env, check=True)
    if args.write_ledger:
        if args.report is None:
            p.error('--write-ledger requires --report')
        write_ledger(read_hits(args.report))
    if args.report:
        check_hits(read_hits(args.report))
    else:
        rows = validate_inventory()
        print(f'Validated {len(rows)} grammar alternative obligations.')


if __name__ == '__main__':
    main()
