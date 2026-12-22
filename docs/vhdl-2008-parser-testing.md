# Running and extending the M0/M1 parser suite

The initial M0/M1 suite implements representative tests for all 34 P0 families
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
output. Eight Catch2 test groups exercise the catalog, supplemental token/keyword
inventories, AST details, parser reuse, and the static-analysis boundary; CTest
also runs the manifest validator. A test group is not an individual language case.

## Catalog contract

[parser_2008_cases.json](../tests/parser_2008_cases.json) contains complete design
files, LRM references, family membership, a rule/obligation anchor, priority,
edition, encoding, and separate L/G/A/S expectations. Sources live under
[inputs/parser_2008](../tests/inputs/parser_2008). Most fixtures intentionally do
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
grammar validity. M2–M4 still own full production/prose-rule expansion, broader
static legality and AST fidelity, encoding, PSL, directives, audited library
corpora, fuzzing, and performance work.
