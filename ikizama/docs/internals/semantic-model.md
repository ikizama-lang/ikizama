# The semantic model and the formatter (`src/core/compiler`)

Notes for who works on what the tools read of a program: how it is made and what a change must not forget. The tasks
(`Txx`, `Uxx`) are those of the plans in `docs/`.

## The files

Beside the files that the notes below name. A class is divided in files by what its members do (T92); what those files
share is in an internal header.

- `builtinmembers.cpp`: The members of the types of the language: the containers (T35a, T44e), the enums, the errors.
- `componenttrees.h`: U19: the components for the semantic model: their trees as plain data and the names that they
  declare.
- `designeredits.h`: the text of a file with its tokens, and the replacements that an operation makes in it.
- `designerlayout.cpp`: the members written, moved and removed with the layout of the text around them.
- `designeroperations.h`: an operation on the objects of a component, made into the replacements of the text.
- `formatcomponents.cpp`: the components (U19).
- `formatdeclarations.cpp`: the declarations: variables, functions, classes, enums.
- `formatexpressions.cpp`: the expressions and the patterns.
- `nametext.h`: The names in a text being typed.
- `semanticmodelbuilder.h`: `SemanticRecorder::Builder`, the model made of what the compilation recorded
  (`SemanticRecorder::finish()`), a method for each part: `semanticmodelbuilder.cpp` the scopes, the symbols and their
  occurrences, `semanticclassmembers.cpp` the members of the classes, `semanticoutline.cpp` the structure of the files.
- `semanticmodeltrees.cpp`: the queries about the trees of the components (U19) and the attributes.
- `sourceformatter.h`: T52: the formatter walks the syntax tree to know the structure of the code (statements, blocks,
  lists, operators), and writes the tokens of the source in their order, with a cursor: every token is written once,
  with its own text and its comments. Only the spaces and the line breaks between them are its choice. The text is
  checked at the end: scanned again, it must give the same tokens and comments.

## The semantic model

- The semantic model of the tools (T50): `semanticmodel.h` (`SemanticModel`: symbols, occurrences, scopes with their
  ranges, expression types, member accesses, calls; queries `symbolAt`, `definition`, `references`, `visibleSymbolsAt`
  (also after `a::`), `membersAt` (after `p.`), `signatureAt`, `typeAt`, `documentSymbols`; plain data, UTF-16 offsets
  like LSP), built by `semanticrecorder.h` (`SemanticRecorder`, fed by `Environment::define()`, the
  `ExpressionAnalyzer` and the `Compiler` only when `CompilationOptions::semanticModel` is set: no cost otherwise).
- For code being typed the scanner recovers from its errors (`Scanner::setRecovery`), the parser keeps the statement
  after some errors (missing `;`, `)`, `]`, expression → `ErrorExpr`, member name after `.` → `Token::isMissing()`;
  only the first error of a statement is reported) and the compiler runs on the partial tree in tolerant mode, its
  diagnostics not reported: the diagnostics never depend on the model. The scanner keeps the `//` comments as trivia
  of the next token (`Token::comments()`), the parser turns them into documentation (`Parser::documentation()`). A new
  syntax or kind of symbol must be recorded too (tests: `semanticmodeltests.cpp`; every prefix of `tests/programs` in
  `semanticmodelfuzztests.cpp`, CTest `compilertests_semantic_fuzz_*`, `IKIZAMA_FUZZ_ALL=1` for every character). U19,
  the components: symbol kinds `Property`/`Signal`/`Object` (the hidden names of the generated code are left out), the
  scope `Component` (its members visible by name in its range: the scopes inside it become its children in
  `finish()`), `Occurrence::spelling` (`onOpened` is the signal `opened`: `written()` gives the new name to a rename),
  the trees of the objects with the place of every member (`components()`, `ComponentTree`, from the AST by
  `TreeBuilder`: the base of U35), `treePositionAt()` (the member that can be written at an offset, from the tokens
  before it), `assignedTypeAt()`; in the tree the parser recovers member by member (`synchronizeMember()`).
- Tests `semanticcomponenttests.cpp`. The compiled libraries keep their documentation and the names of the values of
  the signals (`.ikb` 4.27, `Function::documentation()`, given to the model by `Compiler::documented()`).

## The formatter

- The formatter (T52): `formatter.h` (`formatSource()`, `FormatOptions` width 120/indent 4, `FormatterError`), a
  Wadler-style document algebra in `src/formatdoc.h` (groups, `LineSuffix` for trailing comments, `Barrier`, `Flat`)
  and `src/formatter.cpp`, which walks the AST for the layout but emits the original tokens through a cursor
  (`take`/`glue`; literals never rewritten) and the comments from the trivia.
- Every run checks its output: same tokens and comments after a rescan, and in Debug the same AST (`AstPrinter`); a
  file with syntax errors is left alone. A new syntax must be laid out there too (cases in `tests/format/*.iki` +
  `.expected`, `IKIZAMA_BLESS=1`; `FormatterTests.ProgramsAndExamples` formats every program twice). Used by
  `ikizama-dev fmt` (`apps/ikizama-dev/format.cpp`) and the LSP (`textDocument/formatting`, `rangeFormatting`,
  `initializationOptions.format`).
- Formatted and checked: `examples/` (`e2e_format_examples`) and the ```` ```ikizama ```` blocks of
  `guide.md`/`embedding.md`; not `tests/programs` (positions in the expectations), the LSP/DAP workspaces.
- U19: the `.ikui` files (`FormatOptions::components`, by the extension in the tools): an object, a handler and a
  condition of a tree written on one line stay there while they fit
