# IEEE 1076-2008 parser test plan

Status: M0, M1, and M2 have implementations with explicit coverage gaps; M3–M4 remain planned. See
[implementation and test instructions](vhdl-2008-parser-testing.md).
Baseline: repository commit `720c166`, inspected 2026-12-22.
Target: VHDL-2008 source acceptance, rejection, parse structure, and diagnostics.

## 1. Standard analysis and scope

Use **IEEE Std 1076-2008**, rather than a synthesis subset or the latest VHDL
revision, as the language baseline. The standard defines syntax and semantics;
its grammar alone does not determine whether every description is legal.
Annex C is a useful syntax index, but is informative: resolve questions against
the corresponding normative clause. Embedded PSL also requires the referenced
IEEE Std 1850-2005 VHDL flavor and simple-subset rules. These distinctions follow
the LRM's introductory conventions and incorporation of PSL.
[IEEE edition record](https://standards.ieee.org/ieee/1076/3666/),
[LRM, 1.3 and Annex C](https://faculty-web.msoe.edu/johnsontimoj/Common/FILES/VHDL_2008.pdf).

This plan turns that structure into independent test obligations:

| Area | LRM references | Test responsibility |
| --- | --- | --- |
| Source characters and tokens | 15 | Encoding boundary, token recognition, separators, comments, reserved words, directives |
| Design structure | 3, 4, 13 | All design units, context attachment, declarations, bodies, configurations |
| Data and interfaces | 5–7 | Types, constraints, objects, generics, ports, associations, specifications |
| Names and expressions | 8, 9 | Name chains, ambiguities, operator structure, literals, aggregates |
| Statements | 10, 11 | Every sequential and concurrent alternative, including verification constructs |
| Analysis boundary | 12, 13; legality rules throughout 3–11 | Parse legal syntax even when names or types cannot be resolved; separately test static legality |
| Elaboration boundary | 14 | Preserve information needed by elaboration; hierarchy and execution are separate suites |
| Environment | 16 and accompanying package sources | Parse representative attributes and version-pinned package declarations and bodies |
| Procedural interface | 17–23, normative Annex B | VHPI implementation and C header conformance are outside parser scope |
| Standard directives | 24, with 15.11 | Directive recognition, source boundaries, and declared support policy |

The tables below specify original test designs, not a reproduction of the LRM.
Clause references are traceability anchors. Before claiming full conformance,
expand every applicable production and textual legality rule into the coverage
ledger described in section 9; these test families are the starting inventory.

### Phase contract

Record the expected outcome separately for each phase:

| Code | Phase | Required observation |
| --- | --- | --- |
| L | Lexer | Correct token kinds, spelling, boundaries, and locations; lexical errors reported |
| G | Grammar | Whole design file consumed through EOF with no error recovery counted as success |
| A | AST construction | Correct node variants, children, order, flags, and available source locations |
| S | Static analysis | Visibility, overload resolution, type, placement, and other static legality checks |
| E | Elaboration | Binding, hierarchy, generic-dependent checks; integration coverage only |

`L/G/A accept; S reject` is a valid expected result. For example, an assignment
to an undeclared name must still be representable as syntax. Conversely, successful
name resolution does not establish that the parser constructed the right expression.
The implementation may combine checks, but test results must retain their phase.
Textual legality rules with no dependency on symbol lookup may be checked during
AST construction; record that policy rather than incorrectly calling them BNF errors.

Simulation scheduling, numerical package results, synthesis eligibility, PSL
monitor execution, and VHPI behavior need other test plans. An implementation
support limitation remains a conformance gap even when deliberately deferred.

## 2. Repository baseline and immediate risks

Inspection found the following concrete starting points:

| Evidence | Implication for testing |
| --- | --- |
| `src/grammar/vhdlLexer.g4`, `src/grammar/vhdlParser.g4` | Test generated tokens and parse trees independently of the handwritten AST builder |
| `src/parser/context_parser.cpp` | Grammar acceptance needs a second assertion that AST conversion preserves the construct |
| `src/parser/parser.h` | Public entry points are `parse_str()` and `parse_file()`; both eventually invoke `design_file()` and AST conversion |
| `design_file: design_unit* EOF` | Add empty-input policy and trailing-garbage cases; compare the zero-unit alternative with the LRM requirement |
| `syntax_error_logger.cpp` | `_errors` is appended to and no clearing operation is visible; prioritize invalid-then-valid reuse of one parser instance |
| Lexer keyword declarations and commented PSL alternatives | Nine reserved words listed below have no keyword token; PSL is a documented coverage gap |
| Lexer comment says tool directives were removed | Add directive recognition and explicit unsupported-policy tests |
| Recursive expression rules differ from LRM factoring | Prioritize forbidden operator chains as well as AST precedence |
| Separate generate-body rules | Exercise declarations, optional `begin`/inner `end`, branch labels, and nested branches |
| Lexer character tables and encoding conversions | Audit the Latin-1 repertoire, extended identifiers, UTF-16 conversion, and file/string consistency |
| `tests/test.cpp`, `tests/embedded_vhdl_test.cpp` | Current Catch2 coverage emphasizes elaboration/overloading and embedded-resource integrity |
| `src/CMakeLists.txt` | Eleven additional CLI smoke tests check successful parsing, without detailed AST or negative oracles |
| `tests/inputs/minimal/invalid/unsupported/` | `wait`, `after`, and `real` are legal language features in suitable contexts; existing snippets also need complete design-unit wrappers |
| `contrib/std/env.vhdl`, `contrib/std/reflection.vhdl` and package headers | Bundled sources include 2019-era material; provenance and edition must be checked before using them as 2008 conformance oracles |
| External corpus shell scripts | Sources are unpinned, filtered, and passed to a combined parse/elaboration CLI; replace this as the conformance oracle with per-case results |

The missing keyword tokens observed are `assume`, `assume_guarantee`, `cover`,
`fairness`, `restrict`, `restrict_guarantee`, `strong`, `vmode`, and `vprop`.
`default` already has a lexer token; its presence does not establish PSL clock
syntax support. Test all reserved words, including these, as prohibited basic
identifiers, and test their extended-identifier counterparts as positive controls.

Baseline validation: `ctest --test-dir build/Debug --output-on-failure` passed
17/17 registered tests using the existing Debug build. This is a regression
baseline, not a measurement of standard coverage or a fresh-build certification.
No parser defects are claimed to have been reproduced by this document review.

## 3. Test design and fixture contract

Each inventory row below is a **family**, expanded into individually named cases.
Use priorities P0 (first implementation), P1 (language breadth), and P2 (scale and
extended interactions). P1 features are still required for full parser conformance.

For every applicable production alternative create:

1. A minimal legal case and an AST assertion identifying that alternative.
2. Optional-part cases: absent, present, and independent combinations.
3. Repetition boundaries: minimum, two, and several elements; empty only where legal.
4. A focused negative case with one defect, plus the nearest legal control.
5. At least one enclosing-context case and one interaction with another feature.

Wrap fragments in complete design files for the public API. Rule-level tests may
use fragments, but must name the entry rule and explicitly assert EOF. Do not
infer validity from a fixture's directory name. For reused contexts, avoid adding
unrelated unresolved names to a syntax-negative case.

Suggested layout (new paths, not existing implementations):

```text
tests/inputs/parser_2008/
  lexical/ design_units/ declarations/ names/ expressions/
  sequential/ concurrent/ psl/ directives/ diagnostics/ integration/
tests/parser_2008_cases.json
tests/parser_2008_test.cpp
tests/parser_2008_ast_test.cpp
```

Keep validity in metadata rather than making it implicit in directories. A case
record should be machine-readable, for example:

```json
{
  "id": "E01-add-multiply",
  "family": "E01",
  "clauses": ["9.1", "9.2"],
  "standard": "2008",
  "priority": "P0",
  "source": "expressions/e01_add_multiply.vhd",
  "entry": "design_file",
  "encoding": "UTF_8",
  "library": "work",
  "analysis_order": [],
  "expect": {"L": "accept", "G": "accept", "A": "accept", "S": "accept"},
  "ast_assertions": ["assignment.rhs = add(name(a), multiply(name(b), name(c)))"],
  "diagnostics": [],
  "status": "planned"
}
```

The AST assertion notation is conceptual; implement assertions against this
repository's node types. Negative records additionally specify diagnostic phase,
source name, line, column, and offending token or span. Semantic checks must be
enabled explicitly; absence of an S result means untested, not pass. Track known
failures with issue ID, owner, and rationale; report an unexpected pass so obsolete
exceptions are removed. A missing fixture is an error, never a skipped success.

## 4. Language coverage inventory

### Lexical and source representation

| ID / priority | References | Positive cases and structural oracle | Negative or boundary cases |
| --- | --- | --- | --- |
| L01 / P0 | 15.2–15.4 | Basic identifiers, allowed letters/digits, single internal underscores, keyword prefixes, mixed case | Leading/trailing/doubled underscore, leading digit in identifier position; distinguish multiple legal tokens from one invalid token |
| L02 / P0 | 15.4, 15.10 | Extended identifiers with spaces, reserved spellings, doubled internal backslashes; preserve exact spelling | Missing terminator, empty identifier; verify extended names are case-sensitive and distinct from basic names at S |
| L03 / P0 | 15.10 | Generate a case for every 2008 reserved word in lowercase, uppercase, and mixed case | Basic declaration using each word must fail; escaped control must pass; identifiers merely containing keywords must pass |
| L04 / P0 | 15.3 | Every single/compound delimiter and adjacent token boundary | Longest-match cases for `<=`, `<>`, `=>`, `**`, `<<`, `>>`, `??`, and all matching relations; whitespace must not create compound tokens |
| L05 / P0 | 15.5 | Decimal/based integer and real forms, exponents, embedded underscores; retain original spelling | Misplaced underscores, missing exponent/radix terminator; separately classify invalid base, digit-for-base, and integer negative-exponent restrictions under literal legality |
| L06 / P0 | 15.6–15.7 | Character and string literals, empty string, doubled quotes, apostrophe character, parentheses near qualification | Unterminated literal, physical newline in a literal; delimiters and comment openers inside strings remain literal content |
| L07 / P0 | 15.8 | Binary/octal/hexadecimal, signed/unsigned and decimal bit strings, explicit length, mixed case, empty payload, permitted nonbinary characters | Broken quoting/prefix; distinguish lexical form from base-specific payload and length legality; retain length/base/sign fields |
| L08 / P0 | 15.9 | Line comments at EOF; multiline delimited comments; comments between tokens; comment-like text inside literals | Unterminated block; block comments close at the first terminator and do not nest; CR, LF, CRLF line-comment boundaries |
| L09 / P1 | 15.2–15.3 | Space/tab/format separators allowed by the LRM, LF/CRLF, final newline absent; Latin-1 graphic characters in allowed contexts | Nonprinting characters in prohibited contexts; encoding policy for BOM and malformed byte sequences; allow the documented repertoire in comments |
| L10 / P1 | API contract; 15.2 | Equivalent Latin-1 and UTF-8 input; explicit UTF-16 policy; file/string token and AST equivalence | Odd UTF-16 byte count, endian/BOM handling, malformed UTF-8; test documented file fallback separately from strict string behavior |

### Design units, declarations, and interfaces

| ID / priority | References | Positive cases and structural oracle | Negative or boundary cases |
| --- | --- | --- | --- |
| D01 / P0 | 3.2–3.3, 13.1 | Minimal entity/architecture; optional end keyword/name; entity statements; ordered units | Missing `is`, `begin`, `end`, semicolon; mismatched end identifier is a separate textual legality test |
| D02 / P0 | 13.3–13.4, 12.4 | Library/use/context clauses and declarations; multiple selected names; context attached to the following unit | Dangling context item, malformed list; context for one primary unit must not leak into the next primary unit; secondary-unit inheritance checked at S |
| D03 / P1 | 3.4, 7.3 | Nested block/component configurations, binding aspects, open/entity/configuration aspects, verification-unit binding | Missing `end for`, malformed architecture selector/map; unresolved bindings accepted by G and rejected later where required |
| D04 / P0 | 4.7–4.9 | Package declaration/body, empty declarations, deferred constants, nested packages and package instantiation | Wrong end form; declaration/body pairing and deferred-constant completion checked separately at S |
| D05 / P1 | 4.2–4.4, 6.5 | Procedure/function declarations/bodies, purity, operator designators, parameters, generic headers and subprogram instantiation | Missing return type/body separators; illegal operator symbol or parameter form; body conformance belongs to S |
| D06 / P1 | 5.2, 6.2–6.3 | Enumeration, integer, real and physical types; primary/secondary units; subtypes and null ranges | Missing bounds/units terminators; invalid unit relationship or static bounds checked at S |
| D07 / P0 | 5.3, 6.3 | Constrained/unconstrained arrays, multidimensional indexes, records, arrays of unconstrained elements, nested element/record constraints | Missing index or element type, malformed `range <>`; incompatible constraints accepted as syntax and rejected at S |
| D08 / P1 | 5.4–5.6 | Incomplete/access/file types; protected declaration and body with methods and private state | Broken protected end form; incomplete type completion and protected method restrictions at S |
| D09 / P0 | 6.4 | Constant/signal/variable/shared-variable/file declarations, identifier lists, defaults, bus/register kind and file open information | Missing colon/type/initializer expression; ordinary shared-variable legality checked against strict 2008 rules at S |
| D10 / P0 | 6.5 | Generic and port lists, object classes, all modes, defaults, omitted permitted class/mode syntax | Empty/malformed list, trailing separator, misplaced port/generic clauses; illegal class/mode combinations classified by rule |
| D11 / P1 | 4.4, 4.9, 6.5 | Generic types, subprograms and packages; interface-package maps, box/default forms; entity/package/subprogram generic use | Missing `new`, bad generic syntax; actual/formal category and generic contract errors at S |
| D12 / P0 | 6.5.7 | Positional/named/mixed associations where legal, `open`, expression and conversion actuals, generic and port maps | Missing `=>` operand; duplicate/unknown formal, positional-after-named and illegal `open` are separately attributed legality checks |
| D13 / P1 | 6.6–6.10 | Object/nonobject aliases, signatures, attributes, components, group templates and groups | Broken signature delimiters; wrong entity class, group arity, alias target or subtype checked at S |
| D14 / P1 | 7.2–7.4 | Attribute/configuration/disconnection specifications; entity lists, `all`, `others`, guarded signals | Missing `of`, `:`, `is`, `after`; decoration placement/type and binding compatibility at S |

### Names, expressions, and ambiguity

| ID / priority | References | Positive cases and structural oracle | Negative or boundary cases |
| --- | --- | --- | --- |
| N01 / P0 | 8.2–8.6 | Simple/selected/indexed/slice/attribute names, dereference `.all`, chained prefixes, attribute arguments/signatures | Missing suffix/index/attribute; preserve every chain component and distinguish explicit slices from call-like forms |
| N02 / P1 | 8.7 | External signal/constant/variable names; package, absolute and relative paths; indexed generate labels | Missing subtype, class, colon or closing `>>`; hierarchy existence and object-class compatibility checked at S/E |
| N03 / P0 | 8, 9.3 | Paired `f(x)`, `a(i)`, type conversion and discrete-range slice cases; qualification versus attribute versus character literal | Syntax-only AST may retain ambiguity; S must resolve against declarations without losing operands or source text |
| E01 / P0 | 9.1–9.2 | Each operator class, mixed-precedence pairs, left association of legal repeated operators, explicit parentheses | Assert tree shape; chained relation, chained shift, and unparenthesized repeated exponentiation must be rejected by the grammar |
| E02 / P0 | 9.1–9.2 | Each legal homogeneous logical chain; one `nand`/`nor` relation pair; parenthesized mixed logic | Reject unparenthesized mixed logical chains and repeated `nand`/`nor`; parentheses give positive controls |
| E03 / P0 | 9.1–9.2 | Unary sign, `abs`, `not`, unary reductions and `??`; parentheses with other operators | Reject forbidden unary combinations and missing operands; exercise `-a * b` versus `(-a) * b` as different structures |
| E04 / P0 | 9.2.3 | All six matching relational operators next to ordinary relations and compound delimiters | Broken `?` sequences; operator kind must survive AST conversion; operand legality is S |
| E05 / P0 | 9.3 | Parenthesized expression, positional/named record and array aggregates, ranges, alternatives, `others`, nested aggregates | Missing choice/value/arrow, trailing comma; ordering/coverage/overlap and contextual type errors at S |
| E06 / P1 | 9.3 | Qualified expressions, type conversions, allocators, physical literals with/without explicit magnitude | Missing qualified operand or allocated subtype; access-type and physical-unit resolution at S |
| E07 / P1 | 9.4–9.5 | Expressions in bounds, generate conditions and choices using valid static forms | S rejects nonstatic forms where required; G must accept the same expression in a context that allows it |

### Sequential and concurrent statements

| ID / priority | References | Positive cases and structural oracle | Negative or boundary cases |
| --- | --- | --- | --- |
| S01 / P0 | 10.2–10.4 | Every legal wait-clause combination and order; assert/report with optional report/severity | Swapped wait clauses, missing condition/timeout; wait in a sensitivity-list process is a later legality check |
| S02 / P0 | 10.5 | Simple/conditional/selected signal assignments; waveform lists, `null`, `unaffected`, `after`, transport, inertial and reject | Missing waveform/choice, malformed reject ordering; timing values and target legality tested separately |
| S03 / P0 | 10.5 | Simple/conditional/selected force assignments; release with absent/in/out mode | Missing force value or unexpected release value; AST must retain assignment category and mode |
| S04 / P0 | 10.6 | Simple/conditional/selected variable assignments, aggregate targets and matching selection forms | Confusion of `:=` with `<=`, missing branch/selector; use AST assertions to identify assignment category |
| S05 / P0 | 10.8–10.10 | If/elsif/else, ordinary/matching case, for/while/infinite loops, labels and optional end labels | Unclosed blocks, empty required alternative lists, malformed matching-case markers; label agreement and case coverage at S |
| S06 / P1 | 10.7, 10.11–10.14 | Calls with/without arguments, next/exit with labels/conditions, return with/without value, labeled null | Missing expression/label operand; invalid loop target or function/procedure return form at S |
| C01 / P0 | 11.3 | Process with no/explicit/`all` sensitivity; optional `is`; declarations; postponed process and end forms | Empty explicit list, missing body delimiter; sensitivity/wait restrictions at S; process kind retained |
| C02 / P0 | 11.4–11.6 | Concurrent calls/assertions; simple/conditional/selected signal assignments; postponed and guarded alternatives where permitted | Sequential-only syntax in concurrent region; missing map/waveform punctuation; preserve all flags |
| C03 / P0 | 11.7 | Component, direct entity and configuration instantiations; architecture selection; optional maps and component keyword | Missing mandatory label or unit name, maps in wrong order; binding and interface matching at S/E |
| C04 / P1 | 11.2 | Blocks with/without guard and `is`, interfaces/maps, local declarations, nested statements | Broken guard parentheses or block end; guard type and guarded-target restrictions at S |
| C05 / P0 | 11.8 | For-, if/elsif/else- and case-generate; branch labels; nested generates; declarations and optional inner end forms | Missing label/`generate`, malformed branch terminator; test every legal body boundary, especially branches followed by another branch |

### PSL, directives, and the predefined environment

VHDL-2008 adds substantial parser surface in generics and embedded verification;
use these as dedicated feature suites, not only incidental library inputs.
[Generics and PSL overview](https://www.doulos.com/knowhow/vhdl/vhdl-2008-major-enhancements),
[operator, literal, and statement examples](https://www.doulos.com/knowhow/vhdl/vhdl-2008-easier-to-use).

| ID / priority | References | Positive cases and structural oracle | Negative or boundary cases |
| --- | --- | --- | --- |
| P01 / P1 | 1.3.5, 6.11, 11, 13; IEEE 1850-2005 | Native PSL clock/property/sequence declarations, directives and verification units in every allowed region | Wrong region, missing delimiter, illegal nesting; VHDL-only identifiers versus keywords reserved within PSL |
| P02 / P1 | Same as P01 | Nested temporal expressions in the supported simple subset, VHDL expression embedding, clocks and verification-unit binding | Malformed temporal expressions; simple-subset restrictions receive their correct legality phase; full 1850 grammar audit required before a PSL conformance claim |
| P03 / P1 | Implementation option | If supported, comment-embedded PSL with explicit enable/disable modes | Ordinary comments must remain comments by default; native PSL acceptance must not depend accidentally on the comment option |
| T01 / P1 | 15.11, 24 | Directive token boundaries, line termination, metadata and source positions; declared handling of recognized/unknown directives | Malformed directive headers and truncated input; distinguish unsupported processing from malformed VHDL; protected payload stays opaque to the VHDL grammar |
| B01 / P1 | 16.2 | Representative value/type/range/signal/function attributes, arguments and chained attribute prefixes | Broken quote/signature syntax; invalid prefix, dimension or named attribute argument at S |
| B02 / P1 | 16.3–16.11, Annex A | Parse edition-pinned standard package declarations, bodies, instantiations and synthesis contexts; assert nonempty expected units and declarations | Test each source independently; standard-file implementation placeholders need explicit adaptations; no silent body exclusion |
| B03 / P1 | 12–14, 16 | Integrate representative `std`/`ieee` uses, overloads, generic packages, user libraries and multiple files | Missing/ambiguous declarations, context visibility, wrong analysis order; maintain separate S/E expectations |

Directive tests cover recognition and functional boundaries. Cryptographic
processing is outside this parser plan. For an intentionally unsupported feature,
test a clear diagnostic and retain a separate failing conformance obligation.

## 5. Concrete first fixtures and expected results

Create these first because they expose parser-specific errors with small inputs.
The examples are fragments to insert into a complete, otherwise legal fixture.

| Case ID | Fragment or scenario | Required result |
| --- | --- | --- |
| E01-add-multiply | `z := a + b * c;` | G/A accept; tree `add(a, multiply(b,c))` |
| E01-left-subtract | `z := a - b - c;` | G/A accept; tree `subtract(subtract(a,b),c)` |
| E01-parentheses | `z := (a + b) * c;` | G/A accept; multiply root, add on the left |
| E01-exponent-chain | `z := a ** b ** c;` | G reject; `(a ** b) ** c` and `a ** (b ** c)` are positive controls |
| E02-mixed-chain | `z := a and b or c;` | G reject; `(a and b) or c` accepts |
| E02-nand-chain | `z := a nand b nand c;` | G reject; `(a nand b) nand c` accepts |
| E03-reduction | `z := and bits;` | G/A accept; unary reduction node with one operand |
| L03-assume-name | `signal assume : bit;` | Reject reserved basic identifier; `signal \assume\ : bit;` accepts |
| L07-sized-hex | `signal x : bit_vector(5 downto 0) := 6X"0F";` | L/G/A accept; retain explicit length 6 and hex base; S accepts |
| C01-all | `process(all) begin y <= a; end process;` | G/A accept; distinguish `all` from absent sensitivity |
| S04-conditional | `z := a when cond else b;` inside a process | G/A accept as conditional variable assignment |
| N03-call-index | Same `f(x)` spelling with function and array declarations in separate fixtures | G/A preserve argument structure in both; S resolves to different denotations |
| B03-unknown-name | `y <= missing_signal;` with declared `y` | G/A accept; S rejects unresolved name |
| D01-end-name | `entity e is end entity other;` | G accepts its syntactic form; textual legality rejects the mismatched name at the documented phase |
| R02-reuse | Invalid file, then minimal legal entity using the same parser | First call reports its error; second succeeds without stale diagnostics |
| R01-trailing | Legal entity followed by `@` | G rejects remaining input; a returned partial AST cannot count as success |

Do not use simulation values as a substitute for these AST oracles. In particular,
integer arithmetic, overloaded operators, and syntactically forbidden chains can
make value-based tests misleading.

## 6. Diagnostics, resilience, and scale

| ID / priority | Test | Acceptance criterion |
| --- | --- | --- |
| R01 / P0 | Empty, whitespace-only and comment-only design file; trailing tokens; unexpected EOF | Record strict LRM expectation separately from any editor convenience mode; public API consumes the whole file |
| R02 / P0 | Valid→valid, invalid→valid, valid→invalid, invalid→invalid; same/different parser instances | No old diagnostics, filenames, library names or prefixes leak; earlier successful ASTs remain valid for the documented lifetime |
| R03 / P0 | Lexer, grammar and AST-conversion failures via file/string inputs and custom source names | Correct phase, source, first useful line/column and error category; no raw crash or successful exit after a parse error |
| R04 / P1 | One error then later valid units; several independent errors | Public API currently throws on accumulated syntax errors: assert that contract; test internal recovery separately, with bounded cascades and progress |
| R05 / P1 | Tabs, CRLF, Latin-1/UTF-8 before an error, EOF error, missing file and unknown embedded resource | Declare line/column indexing and byte/code-point convention; check file/string differences and encoding/I/O error classification |
| R06 / P1 | Repeated AST traversal after parsing additional files and after caught failure | No dangling references or invalid variants; documented owner is the parser/AST factory; ownership limits are explicit |
| R07 / P2 | Deep nesting, long selected names, many declarations/units, huge literals/comments | No crash/hang; bounded diagnostic or documented resource limit; measure time and peak memory |
| R08 / P2 | Grammar-generated legal inputs, token edits, truncation at each token boundary; fixed random seeds | No crash, sanitizer error or nontermination; minimize and retain each reproducible counterexample |
| R09 / P1 | Safe keyword/basic-identifier case changes, insertion of permitted separators/comments | Same normalized structure and legality; preserve changed locations; do not mutate string/character literals or extended identifiers |
| R10 / P2 | Independent parser instances in parallel, if thread safety is a supported contract | Deterministic independent results; do not assume one shared mutable parser is thread-safe |

Start scale measurements at 1x, 2x, 4x and 8x a fixed generated input. Establish
machine/compiler/build-specific baselines before setting thresholds. An initial
CI policy can flag a median runtime or peak-memory increase above 20% for review;
this is an engineering threshold, not a requirement of IEEE 1076. Use explicit
timeouts and memory budgets for fuzzing and hostile malformed input.

## 7. Harness and oracle strategy

Use Catch2 for focused token, AST and diagnostic assertions, integrated with
`catch_discover_tests()`. Keep the combined CLI tests as smoke coverage. The CLI
currently returns the count of caught parse exceptions, while elaboration
diagnostics are printed separately; exit status therefore cannot certify S/E.

The grammar harness should directly instantiate `vhdlLexer`, token stream and
`vhdlParser`, attach collectors to both recognizers, invoke the selected rule,
and assert zero diagnostics plus EOF. It must not depend on private `parser::_parse()`.
The AST harness uses `parse_str()`/`parse_file()` and compares selected structures
through helpers, retaining ambiguity where resolution belongs to S. Test both
layers so an AST conversion exception cannot masquerade as grammar rejection.

For diagnostics, assert phase/location and stable identifying content. Avoid exact
ANTLR message snapshots unless message wording is deliberately a public contract.
For a syntax-invalid fixture require an actual diagnostic or typed parse failure;
an unrelated exception or a timeout is a failed test. Use Catch2 assertions rather
than only CTest `WILL_FAIL`, which cannot establish the reason for failure.

Use GHDL as an independent comparison tool for **complete analyzable cases**:

```sh
ghdl --version
ghdl -a --std=08 --work=work --workdir=<isolated-case-directory> case.vhd
```

Replace the placeholder with a directory created for that case. Record tool
version/build, flags, library mappings and file order; isolate work libraries to
avoid prior results. GHDL analysis includes semantic checks, so a failed analysis
does not prove a grammar error. Native PSL and comment-embedded PSL require
separate capability records; use `-fpsl` only for the latter mode when supported.
[GHDL invocation](https://ghdl.github.io/ghdl/using/InvokingGHDL.html),
[GHDL VHDL/PSL implementation notes](https://ghdl.github.io/ghdl/using/ImplementationOfVHDL.html).

Resolve disagreements by the LRM and fixture review; record reference-tool
limitations instead of changing expected language behavior to match one tool.
An optional second implementation strengthens difficult cases but is not a
prerequisite for each test. No executable reference can replace AST shape checks.

For corpus coverage, import only appropriately licensed fixtures with pinned
revision, origin and standard mode. Partition GHDL tests, third-party examples,
and bundled libraries by edition, expected validity, required libraries and tool
extensions. Run per file or declared multi-file group, retain individual outcomes,
and minimize failures into focused cases. Parse both declarations and bodies;
byte equality of embedded resources is a separate property. Do not infer the
edition solely from a copyright year or from a package retaining an older name.

Version discrimination cases should pair selected 2008-only constructs with
1993/2002 reference runs, and representative 2019-only syntax with strict-2008
rejection. Basic identifiers newly reserved in 2008 need the converse check.
The current parser has no public language-version selector: earlier-version
acceptance is a reference comparison, not a promised current API feature.

## 8. Implementation order and CI

| Milestone | Work | Completion evidence |
| --- | --- | --- |
| M0: trustworthy results | Add phase-aware harness and metadata; reclassify/wrap existing fragments; pin corpus editions | Each case produces a phase-specific result; known gaps remain visible |
| M1: P0 parser core | Reserved words, literals, expression AST and forbidden chains, EOF, parser reuse, basic declarations/statements | All P0 instances pass; no crash or stale-error regression |
| M2: language breadth | Configurations, generic contracts, composite constraints, protected types, external names, full generate bodies, attributes | Applicable non-PSL VHDL grammar alternatives mapped to passing cases or explicit open gaps |
| M3: verification and environment | PSL inventory against 1850, directives, edition-pinned package sources and bodies | Supported feature report plus complete gap register; no unsupported syntax silently discarded |
| M4: sustained regression | Corpus groups, sanitizers, deterministic mutations, fuzzing and scale budgets | Reproducible nightly reports and minimized regression fixtures |

On each change run all deterministic P0/P1 cases, current regression tests and
AST invariants. Label suites by phase, feature and priority so grammar changes
can be investigated quickly. Run corpus, sanitizer and bounded fuzz jobs nightly
or on relevant changes. Use at least one clean Debug and Release build for a
release; add supported compiler/platform coverage, especially for encoding.

## 9. Coverage ledger, reporting, and exit criteria

Maintain a ledger keyed by **LRM clause + production alternative or prose rule**,
with columns for rule description, applicability, fixture IDs, positive case,
negative case, boundary case, AST assertions, phase, implementation status and
issue link. Bootstrap production names from Annex C, then review normative clauses
for restrictions omitted from BNF. Reconcile this list against both `.g4` files
and every handwritten AST conversion branch. Generator code coverage alone cannot
show that the standard's alternatives are implemented.

Report these independently:

- Language coverage: applicable obligations with implemented tests / all applicable
  obligations; planned cases do not count as coverage.
- Conformance pass rate: passing obligations / all applicable obligations, with
  unsupported and known failures visible in the denominator.
- Grammar alternative coverage and AST variant/flag coverage, including combinations
  that share a node variant.
- Negative-test rejection phase and diagnostic-location coverage; false acceptance
  and false rejection counts.
- Corpus pass rate by edition/source; fuzz crashes/timeouts; runtime/memory trends.

Release gates for the declared parser scope:

1. Every applicable lexical rule and grammar alternative has positive and boundary
   coverage; invalid forms and prose-only restrictions have phase-correct negative
   coverage. Unavailable combinations have a reviewed applicability rationale.
2. Every supported AST construct has structural assertions; every P0 family passes.
3. No unexplained false acceptance/rejection, crash, hang, sanitizer finding or stale
   diagnostic remains in deterministic suites. Known limitations have explicit IDs
   and exclude a full-conformance claim.
4. Reference disagreements are resolved or documented as tool limitations with LRM
   evidence. Corpus versions, tool versions, seeds and reproduction commands are saved.
5. Full VHDL-2008 parser claims include the applicable PSL and directive obligations;
   a core-language milestone must state its omissions. Parser conformance alone
   makes no claim about simulation, synthesis, numerical libraries or VHPI.

M0–M2 now have a phase-aware harness, focused fixtures, and family and grammar
alternative ledgers. The baseline observations above describe the repository before
that work. M2 language-breadth evidence and open gaps are documented in the
[testing guide](vhdl-2008-parser-testing.md). The next milestone is M3; full
production/prose-rule auditing and semantic validation are still required before
making a full-conformance claim.
