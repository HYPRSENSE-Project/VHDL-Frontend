# Running and extending the VHDL-2008 parser suite

M0/M1 implement representative tests for all 34 P0 families
in the [test plan](vhdl-2008-parser-test-plan.md). It is not a full language
conformance claim. The [coverage ledger](../tests/parser_2008_coverage.json)
accounts for all 62 families, records deferred work, and inventories corpus
provenance and language editions.

## Run

```sh
cmake --preset Debug
cmake --build build/Debug --parallel 4
ctest --test-dir build/Debug --output-on-failure
```

For focused runs:

```sh
ctest --test-dir build/Debug -L parser2008 --output-on-failure
build/Debug/tests/parser_2008_tests '[parser2008]' --reporter compact
build/Debug/tests/parser_2008_tests '[parser2008]' --reporter junit --out parser-2008-results.xml
python3 scripts/parser_2008_manifest.py
```

The existing GitHub Actions build runs the new tests through CTest automatically.
Catch2 dynamic sections identify individual catalog IDs in failures and JUnit
output. Nine Catch2 test groups exercise the catalog, supplemental token/keyword
inventories, AST details, parser reuse, and the static-analysis boundary; CTest
also runs the manifest validator and grammar-alternative coverage validator. A test group is not an individual language case.

## Catalog contract

[parser_2008_cases.json](../tests/parser_2008_cases.json) contains complete design
files, LRM references, family membership, a rule/obligation anchor, priority,
edition, encoding, and separate L/G/A/S expectations. Sources live under
[inputs/parser_2008](../tests/inputs/parser_2008). Some syntax/AST fixtures intentionally do
not declare expression operands: their S phase is explicitly `not_run`.

- **L:** a separate lexer collector checks errors and selected token kinds/spelling.
- **G:** a separate parser collector checks whole-file acceptance or rejection,
  without invoking AST conversion. Recovery with diagnostics is rejection.
- **A:** both public file and string APIs must construct the expected AST. Negative
  cases must throw `parse_exception`; another exception or a crash cannot pass.
- **S:** an explicitly selected unresolved-name case parses successfully and is
  then rejected by the resolved-AST validator. Existing elaboration regressions
  remain separate; no unrun semantic phase counts as successful analysis.

Diagnostic line numbers are one-based; ANTLR diagnostic columns are zero-based.
AST locations currently use one-based columns. The suite asserts these existing
contracts and checks custom source names and filesystem paths independently.

Each accepted fixture has a compact AST oracle, such as
`rhs=+(a,*(b,c))`, `declarations=type,type,subtype`, or `process=0,1,0`.
The C++ harness interprets a fixed set of oracle keys; an unknown key fails.
Supplemental assertions check operands, named/range aggregate choices, timing,
mode omission, matching flags, association operands and assignment modifiers.

The independent reserved-word list covers all 115 words in three case forms,
with escaped-name and keyword-prefix controls. The delimiter inventory checks
token kind, text, extent, longest match, and separation. These inventories are
written independently of the grammar so a missing grammar token cannot remove
its own test.

To add a case:

1. Write a complete `.vhd` fixture with one focused purpose. Add its catalog
   entry, phase expectations, LRM reference, obligation and AST oracle.
2. For a negative case, specify the first detection location and phase. A legal
   delimiter in an invalid sequence can cause a grammar error rather than a lexer
   error. Use a nearby positive control.
3. Add the case ID to the appropriate family in the coverage ledger. Record any
   remaining limitation explicitly; do not mark a family complete in the sense
   of full production/prose coverage merely because it has a representative case.
4. Run the manifest validator, rebuild, and run CTest. New fixture files trigger
   CMake regeneration; the validator generates the C++ catalog header in the build
   directory without adding a JSON library dependency.

Missing files, duplicate IDs, phase inconsistencies, stale ledger membership,
missing AST oracles, and unaccounted P0 families fail validation. The three former
`minimal/invalid/unsupported` examples are now documented as
[legal fragments](../tests/inputs/fragments/legal/README.md); the catalog exercises
complete wrappers for all three. Bundled libraries and unpinned external corpora
remain explicitly unverified as strict-2008 reference sources.

## Parser changes exercised by the suite

The suite required reserved-word completion, CR line-comment termination, strict
nonempty design files and EOF checking, per-call diagnostic reset, explicit
expression precedence/association and forbidden-chain rejection, preservation of
aggregate elements/choices, direct-entity architecture selection, and optional
inner generate terminators. AST checks also cover inertial delay defaults,
unspecified versus explicit force/release mode, and matching-case/selection flags.

`element_association::choices` now uses `choice_item` so ranges and `others`
survive parsing. `declaration_ref` can refer to record elements. These AST changes
require source updates in downstream code that assumes the old pointer-only
choice vector. The resolver and validator traverse the expanded representation;
record member/aggregate context handling is exercised by existing overloading
regressions and focused semantic checks. This is not a complete record-type
legality implementation.

## Independent reference checks

On 2026-12-22, a separate GHDL build accepted 12 self-contained declaration
fixtures: D01 minimal/end forms, D04 package/empty, D07 composite/unconstrained
element types, D10 explicit/default modes, L01 basic identifiers, L02 extended
identifiers, L03 escaped keyword, and L08 CR/comment boundaries. Each analysis
used `-a --std=08` and a temporary isolated work directory.

The available working reference reported
`GHDL 7.0.0-dev (6.0.0.r156.g81c288c25.dirty)`, LLVM backend, GNAT 10.5.0.
An expression comparison using fully declared operands agreed on eight of eleven
checks. It also accepted unparenthesized repeated exponentiation and reductions
combined with binary operators. The test expectations retain the LRM's single
optional exponentiation production and 9.1 Note 2's reduction-parenthesization
restriction rather than copying that implementation's acceptance. See
[IEEE 1076-2008, 9.1](https://faculty-web.msoe.edu/johnsontimoj/Common/FILES/VHDL_2008.pdf).

Reference analysis is supplementary and not a mandatory CI dependency. In
particular, analysis of fixtures with undeclared operands cannot determine their
grammar validity. Full production/prose-rule auditing, broader static legality, encoding, PSL,
directives, audited library corpora, fuzzing, and performance work remain in the
open gap register and M3/M4. M2 evidence is described below.


## M2 language breadth

M2 added 154 catalog fixtures to the 195-case M0/M1 baseline. Two subsequent
delayed-null waveform regressions bring the catalog to **351 fixtures**.
The 13 additional P1 families are D03/D05/D06/D08/D11/D13/D14, N02,
E06/E07, S06, C04, and B01. Existing P0 families also gain nested constraint,
generate-body, entity-statement, declaration-context, association, and operator
checks. The catalog contains 268 AST-positive and 83 rejection cases. These are
phase-specific results, not a claim that every fixture is a fully analyzable design.

The new structural assertions cover:

- Configuration binding aspects, actual operands/maps and nested architecture blocks.
- Generic formal object/type/subprogram/package categories, box/default/explicit
  package maps, function purity, generic instantiation signatures and actuals.
- Unconstrained array element subtypes, open/recursive array constraints, record
  constraints, element resolution syntax, and physical unit identifiers/magnitudes.
- Protected declarations, private state and method bodies; access/file/incomplete types.
- External name class, package/absolute/relative paths, upward traversal, indexed
  generate path elements and explicit subtype constraints.
- Attribute designators and arguments, qualified allocators, and all generate
  branch declaration regions, optional `begin`/inner `end`, and end labels.
- Entity statement bodies and explicit disconnection signal lists, which earlier
  AST construction discarded.

Parser type marks now preserve a type name separately from its subtype constraint.
For example, `bit_vector(3 downto 0)` has a simple `bit_vector` type mark and an
`array_constraint`; it no longer appears as a slice inside the type mark. Discrete
subtype syntax has a separate grammar rule, which prevents record constraints
from being swallowed as array index subtypes. Existing port tests were updated
to assert the complete range structure and resolved type reference.

These are source-visible AST changes. New fields include recursive element
constraints, unconstrained array element subtypes, subprogram purity/signatures/maps,
physical unit metadata, signal initializers/kinds, external name details, attribute
arguments, and generate-body delimiters. Existing text for external names and
other previously textual nodes is retained. The resolver/validator traverse the
new array constraints and element subtypes, signal initializers and attribute
arguments; parser acceptance still does not establish full generic contract,
staticness, protected-method or hierarchy legality.

## Grammar-alternative ledger

[parser_2008_grammar_coverage.json](../tests/parser_2008_grammar_coverage.json)
accounts for all **444 outer alternatives in 260 current parser rules**, with
normative clause anchors, exact normalized source syntax and stable case witnesses.
The successful catalog parses exercise **434 alternatives**. Of the 10 remaining
rows, six are deferred PSL binding/entity-class paths and four are overlapping
syntax paths, with individual reasons and issue IDs. The two unused helper rules
were removed from the grammar inventory when they were commented out.
For example, integer and real type ranges share syntax, a generate label also
matches a discrete subtype identifier, and `null` waveforms take the expression
path. No unexecuted row counts as covered.

```sh
python3 scripts/parser_2008_grammar_coverage.py
ctest --test-dir build/Debug -R '^parser_2008_grammar_coverage$' --output-on-failure
```

CTest runs a hidden Catch2 driver through the Python validator and writes actual
`alternative<TAB>case` evidence to
`build/Debug/tests/parser_2008_grammar_coverage.tsv`. The driver only records
successful, EOF-consuming parses. ANTLR contexts retain outer-alternative numbers;
the collector normalizes its rewritten left-recursive name rule and optimized
single-token sets against the source grammar. The functional AST, keyword and
token tests remain separate oracles.

A changed grammar, stale witness, unknown alternative, or newly exercised gap
fails validation. After reviewing a grammar/fixture change, an author can explicitly
propose an updated ledger with:

```sh
python3 scripts/parser_2008_grammar_coverage.py \
  --runner build/Debug/tests/parser_2008_tests \
  --report build/Debug/tests/parser_2008_grammar_coverage.tsv --write-ledger
```

Review the resulting diff and gap reasons. The command records observations;
it does not certify LRM conformance. Outer-alternative evidence does not measure
every nested EBNF choice/repetition boundary, all omitted or merged LRM productions,
or prose legality. `M2-COV-NESTED` and `M2-COV-LRM` explicitly retain those audit gaps.
The family ledger also identifies open generic compatibility, staticness/label
checks, external binding, encoding and remaining AST/analysis obligations.

## M2 reference validation

On 2026-12-22, the same independent GHDL build accepted 13 additional complete
checks with `-a --std=08` and separate temporary work directories: the empty
configuration (with its entity/architecture prelude), enumeration/integer/real
ranges, physical units (including based magnitudes), nested/open/multidimensional
array constraints, record and array-of-record constraints, incomplete/access/file
types, explicit file-open information, and a generic package declaration.
Parser-only fixtures with unresolved identifiers were excluded from this analysis
comparison. This reference check is supplemental; the LRM remains the authority.
