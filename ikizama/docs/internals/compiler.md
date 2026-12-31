# The compiler (`src/core/compiler`)

Notes for who works on the scanner, the parser, the analysis and the generation of the code: how it is made and what a
change must not forget. The tasks (`Txx`, `Uxx`) are those of the plans in `docs/`.

## The files

Beside the files that the notes below name. A class is divided in files by what its members do (T92); what those files
share is in an internal header.

- `analysissupport.h`: What the files of ExpressionAnalyzer share.
- `callanalysis.cpp`: the calls: the arguments by position and by name (T63), the overloads.
- `classsupport.h`: What the files of the classes share.
- `compilercalls.cpp`: the calls and the members of the objects.
- `compilercontracts.cpp`: the constraints that a class satisfies (T34c: `#[derive]`, `#[implements]`), the operators
  (T34d).
- `compilerenums.cpp`: the enums (T31), with data too (T64).
- `compilerexpressions.cpp`: the code of the expressions, but the calls and the members.
- `compilerfunctions.cpp`: the functions: declared, anonymous (T56), their default values (T63).
- `compilerhierarchy.cpp`: the inheritance (T34): the hierarchy, the table of the methods, `init`, the class objects
  at run time.
- `compilerlibraries.cpp`: the libraries (T28): what a program exports, the compiled and the native ones that it
  imports.
- `compilerloops.cpp`: the loops, the generators (T43), the errors (T42), and the ways out of them (`return`, `break`,
  `?`) with the finally blocks.
- `compilerstatements.cpp`: the statements, but the loops and what leaves them.
- `compilertypes.cpp`: the types written in the source: the names resolved, the aliases (T30), the unions (T32), the
  type parameters (T33).
- `componentsteps.cpp`: U18: the steps that make a component (ComponentExpr), analyzed: its properties, its values and
  bindings, its handlers, its states, its tree.
- `componentsupport.h`: What the files of the analysis of the components share.
- `containeranalysis.cpp`: the containers, the tuples with their destructuring, and the interpolated strings.
- `foreigndeclarations.cpp`: the declarations, the imports, the parameters and the members as other languages write
  them.
- `foreignexpressions.cpp`: the operators and the expressions of other languages.
- `foreignstatements.cpp`: the statements and the blocks as other languages write them.
- `foreignsupport.h`: What the files of the constructs of other languages share.
- `foreigntypes.cpp`: the types as other languages write them.
- `inferenceanalysis.cpp`: the generic functions (T33): the type parameters found from the arguments, the constraints.
- `matchcoverage.h`: The patterns of a `match` analyzed, and the coverage of the values by them.
- `matchexpr.h`: T32a: the patterns and the arms of `match`, and `match` as a value (as a statement: MatchStmt in
  stmt.h).
- `memberanalysis.cpp`: the members of the classes, of the enums with data and of the basic types, and the writes to
  them.
- `nameanalysis.cpp`: the names (what they are, and the help for the ones not found) and the assignments to them.
- `operatoranalysis.cpp`: the operators (T34d: also the ones of the classes), the `??` and the logical ones.
- `parserdeclarations.cpp`: the declarations: functions, variables, classes, enums, modules.
- `parserexpressions.cpp`: the expressions.
- `parsermatch.cpp`: `match` and its patterns (T32a).
- `parserstatements.cpp`: the statements.
- `parsertypes.cpp`: the types.
- `scannernumbers.cpp`: the numbers (T89: also `0xff`, `0b1`, `0o7`, `1_000`).
- `scannerstrings.cpp`: the strings (raw, on several lines, interpolated, of bytes) and their escapes.
- `scannersupport.h`: What the files of the scanner share.
- `tokentext.h`: The tokens as the messages of the parser name them.
- `typeanalysis.cpp`: the tests of the types and the narrowing (T32), `x?` and `x?.m` (T42, T57), `typeof`.

## Notes

- `src/core/compiler` — `Scanner`, `Parser`, AST (`expr.h`, `stmt.h` + visitors), `ExpressionAnalyzer` (one pass per
  expression: type checking and constant folding, annotated on the nodes), `Compiler` (statements and code generation
  from the annotations), `Environment`, `BlockFunctions` (hoisting), `semanticdiagnostics.h` (wording of the semantic
  errors), `suggestions.h` ("did you mean"), `internalerror.h` (`InternalCompilerError`: bugs of the compiler, not
  user errors), `classes.h` + `compilerclasses.cpp` (classes, T34a: `ClassInfo`/`ClassTable`, methods as functions
  with `this` first, `init` with the fields first; T35a: `list<T>`/`map<K, V>` are built-in types, their methods are
  operations of the `Container` instruction; T44e: the collection functions `xs.map(f)`, `sorted()`, ... in
  `containerMethods()` (`builtinmembers.cpp`), the ones with a `CollectionMethod` written as loops by
  `compilercollections.cpp` (T82: also the ones of the maps and of the generators; one that changes its container goes
  in `changesContainer()` of `compilercomponents.cpp`), `range` a built-in name like `error`), `diagnostics.h`
  (exceptions → `Diagnostic`).
- T55: the keywords and the words reserved for a future version are one table in `scanner.cpp`
  (`Scanner::isKeyword()`, also used by the LSP); a reserved word is a `RESERVED` token, never a name (list in
  `docs/grammar.md`, "Keywords"); a task that gives one a meaning gives it its own token type.
- T34b: attributes `#[name(args)]` before declarations, members and enum values (`attribute.h`: `Attribute` on
  `Stmt::attributes()`, `ClassStmt::Field`, `EnumStmt::Member`; token `HASH_LEFT_SQUARE`), the catalog in
  `attributes.h` (`knownAttributes()`, `checkAttributes()`: E0242–E0245; a new attribute goes there and in
  `docs/grammar.md`), checked by `Compiler::checkAttributes()` (`compilerattributes.cpp`) on every file before
  anything is declared (T78a: with the `ModuleAttributes` of the native modules the file imports, `#[ui::preview]`,
  qualified names in `Attribute::qualifier`; the valid ones of the exports kept in `Export::attributes`, `.ikb` 4.19
  with the table `Function::HostTypes` of the host classes with bases and of the native enums); `#[deprecated]`:
  `Deprecations` by the token of the declaration name (also the tokens made for the names of a compiled library),
  `Deprecations::use()` gives W0009 once per use token (called where the names are recorded for the semantic model,
  also without a recorder); kept by the `.ikl` (format 4.3, `Function::Deprecation`).
- T56: anonymous functions (`FunctionExpr`: `fun (x) { ... }` and `(x) => value`, a `FunDeclarationStmt` marked
  `isAnonymous()` inside) are compiled by the analysis that meets them (`ExpressionAnalyzer::FunctionCompiler` →
  `Compiler::compileFunctionExpr()`, once per node in `m_functionExprs`; the body through `compileFunctionBody()`,
  shared with the declarations), the types left out come from the expected type; `IfExpr` is `if` as a value.
- T58: the methods of the basic types (`s.trim()`, `n.toString()`) are the natives of `strings`/`math` with the value
  first: `basicmethods.h` (the table, shared with the semantic model), a `MemberAccess::Kind::NativeMethod` like the
  methods of the host classes (`MemberAccess::overloads` for `format`, chosen by `analyzeOverloadedCall()`), from the
  registry of the compilation (`Compiler::setNatives()`).
- A walk of the statements that must see inside the bodies uses `exprutils::forEachFunction()` (resolveTypes,
  checkAttributes; the walkers of `blockfunctions.cpp`, `narrowing.cpp` and `firstThis` have their own case).
- T63: default values (`FunDeclarationStmt::defaults()`, computed by the function's prologue,
  `Compiler::compileDefaultValue()`, opcodes `CallWithDefaults`/`GotoIfArgument`) and named arguments
  (`CallExpr::argumentNames()`; `ExpressionAnalyzer::bindArguments()` → `CallExpr::parameterArguments()`, also per
  native overload); a method with defaults has the hidden method `$m` (`addDefaultsMethod()`, not in the vtable, nor
  in the linker's layout) that computes them and dispatches, so overrides inherit them; natives: `NativeParameter`
  (constants filled in by the compiler); `.ikl` 4.4 keeps the parameter names and default flags.
- T57: `a ?? b` is a `LogicalExpr` with `QUESTION_QUESTION` (`Parser::coalesce()`, between the comparisons and `|`;
  `checkCoalesce()`, the type through `commonType()`, shared with `IfExpr`); `x?.m` is a `PropagateExpr` marked
  `isChainable()` inside an `OptionalChainExpr` (the whole postfix chain, also an assignment at its end): the analysis
  picks by the type of x the propagation (T42) or the chaining (`isChaining()`, E0331 when both can be), the chaining
  jumps to the end of the chain (`Compiler::m_chains`, pads for the heights of the stack), the copy of the value
  tested is a `LocalVariable` of the top of the stack (no new opcode).
- T43: generators (`generator<T>`, `VariableType::Generator`, covariant, no tag: E0317 for two in a union): a function
  is a generator when its return type is one and its body has a `yield` (`FunDeclarationStmt::isGenerator()`, set by
  the parser, kept by `flattenClass()`); `YieldStmt` (`yield*` is a hidden `ForStmt` made by the parser,
  `YieldStmt::loop()`); the instruction `Generator`: `Start` after the prologue of the defaults, `Yield` with the
  target of its closing when a `finally` is around it (`Constant none` + `emitReturn()`); a `for` over a generator is
  wrapped by `Compiler::compileWithFinally()` (shared with `try`) whose finally block is `Generator Close`; the
  methods in `containerMethods()` (`CollectionMethod::HasNext`, ..., `toList` a loop).
- Strings in the scanner: `StringForm` (raw `r"..."`, multi-line `"""` with the indentation of the closing line,
  interpolated), one `scanText()`; `\u{...}`; nested `/* */` are `Token::Comment::block` trivia, never documentation;
  numbers (T89: `0xff`, `0b1`, `0o7`, `1_000`, `scanNumber()`/`scanBasedNumber()`, E0011–E0014) keep their text in
  `Token::written()` when it is not the one of the value; tokens have the line of their first character
  (`m_startLine`).
- T90: an int literal is a real where the expected type is (`visit(LiteralExpr)`, `intLiteral()`,
  `takesIntLiteralAsReal()`, `exactReal()`: E0351; the overloads through `expectLiteral()`), never an operand nor a
  value: an analysis that knows the type of a place must pass it as the expected one.
- T30: type aliases (`typename`, `Compiler::resolveAlias()`, hoisted like the classes, block aliases through
  `m_blockAliases`; `Type::alias()` only for the messages, `structuralString()` for `typeof`).
- T31: enums (`EnumInfo`/`EnumTable` in `classes.h`, values are `int` constants in the VM, the `Enum` instruction with
  an `EnumDescriptor` string constant, `common/enums.h`, gives their names).
- T32: unions (`Type::unionOf`, `isAssignable()` instead of `==` in the type checks, `is` and `typeof` through the
  `TypeTest` instruction) and the narrowing of the types: `ExpressionAnalyzer::Facts` of a condition, frames of
  narrowed types kept by the compiler (`m_narrowings`), names never narrowed in `narrowing.h`. Their key is the address
  of the symbol, which lives as long as its scope: a scope ends only with `Compiler::endScope()`, which forgets them.
- T32b: values carry their type at run time: an int its enum (`Constant::p.data.tag`, `Enum Tag`/`ToInt`, set at
  creation), a list/map/function its type when it goes into a union with others of its kind (`ikiobject::m_typeTag`,
  `TypeTest Tag`; `entryTags()`, annotated by the analysis on `Expr::entryTags()`, written by `Compiler::emit()`);
  E0317 only with type parameters.
- T35b: an instance of a generic class or a value of a generic enum takes its type as tag too (`Box<int> |
  Box<string>`); the class constant has the type arguments of the bases (`ClassDescriptor::ancestorTypes()`, `.ikb`
  4.12), matched by `VirtualMachine::hasTypeArguments()` through `bindTypeParameters()`; `undeterminedTest()` → E0350;
  `Option<int>::Some` in types and patterns (`Type::writtenVariant()`).
- T65: `bytes` (`VariableType::Bytes`, immutable like `string`; literals `b"..."` with ASCII and `\xNN`,
  `StringForm::bytes`, token `BYTES`, E0009/E0010; in the VM an `IkiObjectType::Bytes` holding a `RawString`, `.ikb`
  4.22 constant tag 8; `b[i]` and `for` through the `Container` operations, the methods natives of the module `bytes`
  (`bytesMethods()` in `basicmethods.cpp`); `common/bytes.h`: `bytesLiteral()`, the UTF-8 checks; `toText()` returns
  an `error` made by `NativeContext::makeError()`, E0517).
- T62: tuples (`Type::tuple()`, covariant; `TupleExpr`, `t.0` as `MemberAccess::Kind::TupleElement`, instruction
  `Tuple`, `TupleObject`), destructuring through `Pattern` (`VarDeclarationStmt::pattern()`, `ForStmt::patterns()`,
  `DestructureExpr`; hidden `$tuple`/`$element` slots; `ExpressionAnalyzer::matchPattern()`,
  `Compiler::declarePattern()`); walkers use `names()`/`variableNames()`.
- T32a: `match` (`MatchExpr`, `MatchStmt`; arms `MatchArm` with a `MatchPattern`, a guard, a value or a body; token
  `MATCH`): the patterns are analyzed by `ExpressionAnalyzer::analyzeMatchPatterns()` (`matchanalysis.cpp`: the
  `PatternNode`s, the coverage by the usefulness algorithm with the values left out, E0341–E0346, W0010), which writes
  `MatchArm::analysis()` (the alternatives as tests on paths of the value, the names and their types, the narrowed
  type); the code in `compilermatch.cpp` (the value in a slot, the names above it). The names of an arm of a `match`
  expression live in a scope made by the analysis (`Compiler::enterArmScope()`): their slots are known only when the
  code is written, so they have placeholders (`ARM_SLOT_PLACEHOLDER`) that the closures of the arm get replaced in
  `visit(const FunctionExpr&)`; walkers name the patterns with `exprutils::forEachPatternName()`.
- T32c: the coverage compares the parts of a constructor (`Coverage::Part`: a type or a value; a part covers the ones
  inside it, so `Dog` after `Mammal` is W0010); the fields by name of a variant are `Symbol::Kind::Field` symbols in a
  scope per variant (the `namespaceEnv` of the variant's symbol, `EnumInfo::variantFields`,
  `ExpressionAnalyzer::variantFieldSymbol()`), referred to by `s.width` and `{ width: w }`.
- T64: enums with data (`EnumStmt::hasData()`): `VariableType::Sum` (`Type::sumType()`, the enum or a variant
  `Shape::Circle`; the fields in a `SumLayout` owned by `EnumInfo::layout`, weak in the types), a
  `Symbol::Kind::Variant` per variant (called with its fields, or a value), field types by `resolveVariants()`; `is`
  narrows to a variant, `MemberAccess::Kind::VariantField`/`VariantMethod`; in the VM a `TupleObject` with
  `enumTag()`/`variant()`, instruction `Variant` (descriptor lines `Circle(1)`, `Rect{w,h}`).
- T42: error handling (`docs/grammar.md`, "Errors"): the built-in type `error` (`VariableType::Error`, not a keyword:
  `error(...)` is the constructor when no declaration of the name is visible, `VariableExpr::isErrorConstructor()`;
  fields `MemberAccess::Kind::ErrorField`), `x?` (`PropagateExpr`), `panic` (`PanicStmt`), `try`/`catch`/`finally`
  (`TryStmt`): the compiler keeps the `try` statements of the function in `m_tries`; `return`, `?`, `break` and
  `continue` leave through `emitReturn()` and `emitLoopExit()`, which remove the handlers and run the finally blocks
  (one copy of a finally block, two hidden slots with the way out and its value).
- T33: generic functions (`docs/grammar.md`, "Generic functions"), erased: one function whatever the types, checked by
  the compiler. `VariableType::TypeParameter` (`Type::typeParameter()`, unique name per compilation, `TypeConstraint`
  `equatable`/`ordered`/`key`/`printable`/`numeric`, `satisfies()`, `implies()`; T33a: a `printable` value or union is
  printed by `Format ""` when a native has `NativeFunction::convertsToText`, `isConvertedToText()`; T33b: natives can
  have generic overloads, ids of their type parameters = their names, chosen by `matchGenericOverload()` after the
  exact ones; only `convertsToText` natives take an enum as its name), `Type::genericFunction()` and `substituted()`;
  signatures `'T` and `<'T:ordered>(...)->...`. The type parameters are resolved through `m_genericFunctions` while
  `resolveTypes()` walks, then are `Symbol::Kind::TypeParameter` symbols of the scope of the function
  (`FunDeclarationStmt::typeParameterTypes()`, made by every compilation); `first<int>` is
  `VariableExpr::typeArguments()` (`Parser::typeArgumentsFollow()` tells it from a comparison); the analyzer infers
  (`ExpressionAnalyzer::inferCall()`, `instantiate()`).
- T34: inheritance (`docs/grammar.md`, "Inheritance"): fields private by default, methods and static functions public
  (T61b: `public` on them is W0011), `ClassInfo::vtable` and the inherited fields made by
  `Compiler::completeClasses()` after `resolveClassHierarchy()` (the ancestors are shared by the copies of a class
  `Type`); at run time a `ClassObject` per class (made by `NewClass`, kept in the slot of the class symbol,
  `planClassObjects()`), `Method` dispatches through it, `super.m` is a direct call; `super.init(...)` is checked and
  added by `completeInit()`.
- T61: static members (`static var/const/fun`, token `STATIC`): `flattenClass()` puts their statements in the scope of
  the members (after the class), like the members of a namespace; `Symbol::staticOf`/`visibility` (set by
  `Compiler::define()` from `m_staticMembers`), the class symbol's `namespaceEnv` is that scope, `Point::x` finds only
  them (`Environment::findLocal()` never finds a member of a class by its name alone), `checkAccess()` in
  `resolveValue()`, `FunDeclarationStmt::staticOf()`/`memberOf()` (`currentClass()`); `const` fields
  (`ClassInfo::Field::isConst`, `ClassInfo::constAssignments`, `checkConstField()`: E0206); exports `Point::origin`
  with `Export::staticVisibility` (`.ikb` 4.8), host classes `NativeClass::staticFunction()`/`constant()`.
- T34c: the constraints of the classes (`#[derive(...)]`/`#[implements(...)]`, catalog in `attributes.h` with
  `AttributeDefinition::names`): `ClassInfo::derives`/ `implements` (written by `Compiler::declareContracts()`, which
  also generates the derived methods: a `FunDeclarationStmt` with `derived()`, its body the `Derive` instruction,
  `MethodFlags::isDerived` overrides without `override`), `ClassConstraints` shared with the class `Type`
  (`Type::classConstraints()`, filled by `resolveConstraints()` right after the hierarchy, read by `satisfies()`),
  `checkContracts()` (E0247–E0249) after `completeClasses()`; at run time `ClassDescriptor::contracts()` (the indexes
  of `equals`/`compare`/`hash`/`toString` in the table) and the VM calls them through `call()` (`equalValues`,
  `orderedValues`, `keyHash`, `printable`, the maps by hash through `mapFind`/`mapSet`; `CallFrame::fromInstruction`
  for the traces); natives use `NativeContext::lessThan()`/ `printableValue()`; host classes
  `NativeClass::implements()`; `===`/`!==` are `Binary` `Identical`/`NotIdentical`
  (`ExpressionAnalyzer::checkIdentity()`); `.ikb` 4.9.
- T34d: the arithmetic operators of the classes (`#[implements(add, ...)]`, `OPERATOR_CONTRACTS` in `classes.h`;
  methods `add`/`addRight`, ..., `negate`): the overloads of an operator method have hidden names from the second one
  (`add#2`, `writtenMethodName()`; overrides matched by parameter types in `completeClass()`), checked by
  `checkOperators()`; the analysis picks the method (`chooseOperatorMethod()`, `OperatorMethod` on
  `BinaryExpr`/`UnaryExpr`), `Compiler::emitOperatorMethod()` calls it (the right-hand one with the left operand kept
  in its slot); type parameters have a set of constraints (`TypeConstraints`, `'T : add + divide`), a class satisfies
  `add` when its method takes and returns an instance (`resolveOperators()`), and `Binary`/`Unary` call it from
  `ClassContracts::operators` (`.ikb` 4.10).
- User errors are reported to the `DiagnosticBag` and the compilation goes on.

## Diagnostics and fixes

- (`Doc` kind `Choice`: the block of a handler in two layouts), else a member per line; `formatMembers()` lays out a
  fragment at a column (DU15); checked: `gui/lib`, `gui/examples` (`gui_e2e_formatted`) and the ```` ```ikui ````
  blocks of `gui/docs`. - Diagnostics: `common/diagnostic.h` (`Diagnostic`, `Label`, `DiagnosticBag`) and
  `common/diagnosticrenderer.h` (rustc-style text), `common/diagnosticjson.h` (JSON with LSP positions, `ikizamac
  --diagnostics-format=json`, T50). Every error has a code from the catalog [docs/errors.md](../errors.md)
  (D6): a new error must be added there, with a test that produces it (checked by `ErrorCatalogTests`). The libraries
  never print. T66: the fixes (`Diagnostic::fixes`: `Fix` with its `FixEdit`s, `Safe` or `Maybe`; table in
  `docs/errors.md`, "Fixes"): **a new diagnostic whose correction the compiler can write gets one**
  (`semantic::suggestName()` for a close name, `callOn()`, `removeWord()`, `Parser::addMissingToken()`), `Safe` only
  when nothing else can have been meant; the span may be inexact where the source is not at hand: `FixEdit::adjust`
  and `replaced` are resolved, and what does not fit the text dropped, by `prepareFixes()` (`common/fixes.h`) at the
  end of `compileProgram()`. `compiler/fixer.h` (`fixProgram()`: applies and compiles again) is shared by `--fix`
  (`apps/ikizamac/fix.cpp`) and by the LSP (`source.fixAll.ikizama`, the request `ikizama/fixAll`; the code actions
  are the fixes of the current analysis). `FixTests` of `programtests.cpp` makes every fix of every program alone and
  checks that its problem is gone.
- T84: the habits of other languages (`let x`, `c ? a : b`, `null`): `foreign.h` (the tables of the names of values,
  types, functions and methods, used where a name is not found) and `foreignparser.cpp` (members of `Parser`, codes
  E0132–E0136, called by the hooks of `parser.cpp`): **a construct is recognized only where the text cannot be
  Ikizama** (the words stay valid names), told by `reportForeign()` and read as if it were written well (its tokens
  are replaced), so the rest is still analyzed; the scanner does so for `#` and backticks (`setForeign()`, E0015; T91:
  the exponents, `1e5`, E0016). A new habit gets a program in `tests/programs/foreign` with `// expect-fixed:
  safe|review` (what `--fix`/`--fix-unsafe` writes compiles and is the golden `<name>.fixed`).
  `FixEdit::Adjust::WordInside`: the span holds more than the word to replace. `--errors-format=json`:
  `runtimeErrorToJson()` of the `vm` library (`diagnostics.h`; `embed::Error::json`, T86).

## The pipeline

- `src/core/compiler/.../pipeline.h` — `compileSource()`: scanner → parser → compiler in one call; `compileProgram()`:
  a program with its modules (T26), read through a `ModuleLoader` (`FileModuleLoader`, `MemoryModuleLoader`), compiled
  into one script (`Compiler::compileModules`). Used by the executables and by the test harness. Namespaces (T25) and
  modules are scopes with a name prefix in the scope of the script (`Environment` views, `$<index>::` for the
  modules), flattened into the top-level statements so that hoisting works across them.
