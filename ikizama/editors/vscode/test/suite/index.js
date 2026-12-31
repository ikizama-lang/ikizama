// The tests that run inside VS Code (see test/run.js): the features of the language server through the editor.
// Plain assert, no test framework: run() rejects at the first failure.
'use strict';

const assert = require('assert');
const fs = require('fs');
const os = require('os');
const path = require('path');
const vscode = require('vscode');

const workspace = path.resolve(__dirname, '..', 'workspace');

function uriOf(name) {
    return vscode.Uri.file(path.join(workspace, name));
}

async function waitFor(what, condition, timeout = 30000) {
    const start = Date.now();
    while (Date.now() - start < timeout) {
        const value = await condition();
        if (value) {
            return value;
        }
        await new Promise((resolve) => setTimeout(resolve, 200));
    }
    throw new Error(`timed out waiting for ${what}`);
}

// Opens a file and returns its document, once the server knows it.
async function open(name) {
    const document = await vscode.workspace.openTextDocument(uriOf(name));
    await vscode.window.showTextDocument(document);
    return document;
}

// The position of the n-th occurrence of needle in the document, plus delta characters.
function positionOf(document, needle, delta = 0) {
    const offset = document.getText().indexOf(needle);
    assert.ok(offset >= 0, `${needle} not found`);
    return document.positionAt(offset + delta);
}

async function completionLabels(document, position) {
    const list = await vscode.commands.executeCommand('vscode.executeCompletionItemProvider', document.uri, position);
    return list.items.map((item) => (typeof item.label === 'string' ? item.label : item.label.label));
}

function hoverText(hovers) {
    return hovers.flatMap((hover) => hover.contents).map((content) => content.value ?? String(content)).join('\n');
}

const tests = {
    async extensionStartsTheServer() {
        const extension = vscode.extensions.getExtension('ikizama.ikizama');
        assert.ok(extension, 'the extension is not installed');
        await open('main.iki');
        const api = await extension.activate();
        try {
            await waitFor('the language server', () => api.languageServerRunning());
        } catch (error) {
            throw new Error(`${error.message}: ${api.languageServerProblem()}`);
        }
    },

    // T87: the server of the tools for the assistants, started as VS Code starts it: it answers and sees the workspace.
    async toolsForTheAssistants() {
        const api = await vscode.extensions.getExtension('ikizama.ikizama').activate();
        const [server] = api.mcp.definitions();
        assert.ok(server, 'no server');
        assert.ok(server.args.includes(`--folder=${vscode.workspace.workspaceFolders[0].uri.fsPath}`), server.args.join(' '));
        const call = {jsonrpc: '2.0', id: 1, method: 'tools/call',
                      params: {name: 'check', arguments: {file: 'errors.iki'}}};
        const {spawnSync} = require('child_process');
        const run = spawnSync(server.command, server.args,
                              {cwd: server.cwd.fsPath, input: JSON.stringify(call) + '\n', encoding: 'utf8'});
        const answer = JSON.parse(run.stdout);
        assert.match(answer.result.content[0].text, /undefined variable `missing`/, run.stderr);
        await vscode.workspace.getConfiguration('ikizama').update('mcp.enabled', false, vscode.ConfigurationTarget.Global);
        try {
            assert.deepStrictEqual(api.mcp.definitions(), []);
        } finally {
            await vscode.workspace.getConfiguration('ikizama').update('mcp.enabled', undefined, vscode.ConfigurationTarget.Global);
        }
    },

    async diagnosticsWhileTyping() {
        const document = await open('errors.iki');
        const diagnostics = await waitFor('the diagnostics of errors.iki', () => {
            const found = vscode.languages.getDiagnostics(document.uri);
            return found.length > 0 ? found : null;
        });
        const error = diagnostics.find((d) => d.severity === vscode.DiagnosticSeverity.Error);
        assert.ok(error, 'no error');
        assert.strictEqual(error.code.value ?? error.code, 'E0200');
        assert.match(error.message, /undefined variable `missing`/);
        assert.strictEqual(error.range.start.line, 1);

        // Fixed in the editor (not saved): the error goes away.
        const editor = await vscode.window.showTextDocument(document);
        const start = positionOf(document, 'missing');
        await editor.edit((edit) => edit.replace(new vscode.Range(start, start.translate(0, 7)), 'count'));
        await waitFor('the error to go away', () =>
            !vscode.languages.getDiagnostics(document.uri).some((d) => d.severity === vscode.DiagnosticSeverity.Error));
        await vscode.commands.executeCommand('workbench.action.files.revert');
    },

    // T66: a quick fix in another file, the source action and the command that fix a whole file.
    async fixes() {
        const document = await open('fixes.iki');
        const code = document.getText();
        const actions = async (needle, kind) => {
            const start = positionOf(document, needle);
            const range = new vscode.Range(start, positionOf(document, needle, needle.length));
            try {
                return (await vscode.commands.executeCommand('vscode.executeCodeActionProvider', document.uri, range, kind)) ?? [];
            } catch (error) {
                // The editor cancels a request now and then, and asks again.
                if (error.message === 'Canceled') {
                    return [];
                }
                throw error;
            }
        };
        const find = async (needle, kind, title) => waitFor(`the action "${title}"`, async () =>
            (await actions(needle, kind)).find((action) => action.title === title));
        const errors = () => vscode.languages.getDiagnostics(document.uri).map((d) => d.code?.value ?? d.code);
        const semicolon = await find('siez', vscode.CodeActionKind.QuickFix.value, 'Add `;`');
        assert.strictEqual(semicolon.isPreferred, true);
        const all = await find('siez', 'source.fixAll', 'Fix all the problems with a safe fix');
        assert.ok(await vscode.workspace.applyEdit(all.edit));
        const fixed = code.replace('siez', 'size.toReal();');
        assert.strictEqual(document.getText(), fixed);
        // The function of the module, still private: to review, in the other file.
        const exported = await find('other::hidden', vscode.CodeActionKind.QuickFix.value, 'Export `hidden` from `other`');
        assert.ok(!exported.isPreferred);
        assert.ok(await vscode.workspace.applyEdit(exported.edit));
        const module = await vscode.workspace.openTextDocument(uriOf('fixes_module.iki'));
        assert.match(module.getText(), /^export fun hidden\(\)/);
        await waitFor('no errors', () => errors().every((code) => !String(code).startsWith('E')));
        // The command, on the text before.
        const edit = new vscode.WorkspaceEdit();
        edit.replace(document.uri, new vscode.Range(0, 0, document.lineCount, 0), code);
        assert.ok(await vscode.workspace.applyEdit(edit));
        await vscode.window.showTextDocument(document);
        const result = await vscode.commands.executeCommand('ikizama.fixFile');
        assert.strictEqual(result.fixed, 3);
        assert.strictEqual(document.getText(), fixed);
        assert.strictEqual((await vscode.commands.executeCommand('ikizama.fixFile')).fixed, 0);
        // On save, when it is asked for.
        const editor = vscode.workspace.getConfiguration('editor', {languageId: 'ikizama'});
        const onSave = (value) => editor.update('codeActionsOnSave', value, vscode.ConfigurationTarget.Global, true);
        const original = fs.readFileSync(document.uri.fsPath, 'utf8');
        try {
            await onSave({'source.fixAll.ikizama': 'explicit'});
            // The first save may come before the editor has taken the setting.
            await waitFor('the fixes on save', async () => {
                const back = new vscode.WorkspaceEdit();
                back.replace(document.uri, new vscode.Range(0, 0, document.lineCount, 0), code);
                assert.ok(await vscode.workspace.applyEdit(back));
                await vscode.window.showTextDocument(document);
                await vscode.commands.executeCommand('workbench.action.files.save');
                return fs.readFileSync(document.uri.fsPath, 'utf8') === fixed;
            });
        } finally {
            await onSave(undefined);
            fs.writeFileSync(document.uri.fsPath, original);
        }
        for (const changed of [document, module]) {
            await vscode.window.showTextDocument(changed);
            await vscode.commands.executeCommand('workbench.action.files.revert');
        }
    },

    async completionOfMembers() {
        const document = await open('main.iki');
        const labels = await completionLabels(document, positionOf(document, 'p.x', 2));
        assert.ok(labels.includes('x') && labels.includes('y'), `members of p: ${labels}`);
        assert.ok(!labels.includes('while'), 'keywords after `p.`');
    },

    // T44a: the placeholders of the interpolated strings are expressions.
    async completionInInterpolatedString() {
        const document = await open('main.iki');
        const labels = await completionLabels(document, positionOf(document, 'p.y:', 2));
        assert.ok(labels.includes('x') && labels.includes('y'), `members of p in a placeholder: ${labels}`);
    },

    async completionAfterColons() {
        const document = await open('main.iki');
        const labels = await completionLabels(document, positionOf(document, 'geo::area', 5));
        assert.deepStrictEqual(labels.filter((label) => label === 'area'), ['area'], `members of geo: ${labels}`);
    },

    async hover() {
        const document = await open('main.iki');
        const hovers =
            await vscode.commands.executeCommand('vscode.executeHoverProvider', document.uri, positionOf(document, 'area(', 1));
        const text = hoverText(hovers);
        assert.match(text, /fun area\(w : real, h : real\) : real/);
        assert.match(text, /The area of a rectangle\./);
    },

    async goToDefinition() {
        const document = await open('main.iki');
        const locations = await vscode.commands.executeCommand(
            'vscode.executeDefinitionProvider', document.uri, positionOf(document, 'area(', 1));
        assert.strictEqual(locations.length, 1);
        const location = locations[0];
        const uri = location.targetUri ?? location.uri;
        const range = location.targetSelectionRange ?? location.targetRange ?? location.range;
        assert.strictEqual(path.basename(uri.fsPath), 'geo.iki');
        assert.strictEqual(range.start.line, 1);
    },

    async signatureHelpAndSymbols() {
        const document = await open('main.iki');
        const help = await vscode.commands.executeCommand(
            'vscode.executeSignatureHelpProvider', document.uri, positionOf(document, '2.0)', 0));
        assert.strictEqual(help.signatures[0].label, 'area(w : real, h : real) : real');
        assert.strictEqual(help.activeParameter, 1);
        const symbols = await vscode.commands.executeCommand('vscode.executeDocumentSymbolProvider', document.uri);
        assert.deepStrictEqual(symbols.map((symbol) => symbol.name), ['Point', 'p', 'a']);
    },

    async rename() {
        const document = await open('main.iki');
        const edit = await vscode.commands.executeCommand(
            'vscode.executeDocumentRenameProvider', document.uri, positionOf(document, 'Point {', 1), 'Vector');
        const edits = edit.get(document.uri);
        assert.strictEqual(edits.length, 2, 'the declaration and the constructor');
    },

    // T53: a breakpoint, the stack of the stopped program, an evaluation, the end of the session.
    async debugger() {
        const document = await open('main.iki');
        const line = positionOf(document, 'var a').line;
        const breakpoint = new vscode.SourceBreakpoint(new vscode.Location(document.uri, new vscode.Position(line, 0)));
        vscode.debug.addBreakpoints([breakpoint]);
        const events = [];
        const tracker = vscode.debug.registerDebugAdapterTrackerFactory('ikizama', {
            createDebugAdapterTracker: () => ({
                onDidSendMessage: (message) => message.type === 'event' && events.push(message.event),
            }),
        });
        let ended = false;
        const terminated = vscode.debug.onDidTerminateDebugSession(() => {
            ended = true;
        });
        try {
            assert.ok(await vscode.commands.executeCommand('ikizama.debugFile', document.uri), 'the debugger did not start');
            await waitFor('the breakpoint', () => events.includes('stopped'));
            const session = vscode.debug.activeDebugSession;
            assert.strictEqual(session.type, 'ikizama');
            const trace = await session.customRequest('stackTrace', {threadId: 1});
            assert.strictEqual(trace.stackFrames[0].line, line + 1);
            assert.strictEqual(path.basename(trace.stackFrames[0].source.path), 'main.iki');
            const value = await session.customRequest(
                'evaluate', {expression: 'p.x + 1.5', frameId: trace.stackFrames[0].id, context: 'repl'});
            assert.strictEqual(value.result, '1.5');
            await session.customRequest('continue', {threadId: 1});
            await waitFor('the end of the program', () => ended);
            assert.ok(events.includes('exited'), `events: ${events}`);
        } finally {
            vscode.debug.removeBreakpoints([breakpoint]);
            tracker.dispose();
            terminated.dispose();
        }
    },

    // T53b: a change saved while the program is paused is applied to it; the stopped frame, restarted, runs the new code.
    async applyChanges() {
        const uri = uriOf('reload.iki');
        const original = fs.readFileSync(uri.fsPath, 'utf8');
        const document = await open('reload.iki');
        const line = positionOf(document, 'return "hello').line;
        const breakpoint = new vscode.SourceBreakpoint(new vscode.Location(uri, new vscode.Position(line, 0)));
        vscode.debug.addBreakpoints([breakpoint]);
        const events = [];
        const outputs = [];
        const tracker = vscode.debug.registerDebugAdapterTrackerFactory('ikizama', {
            createDebugAdapterTracker: () => ({
                onDidSendMessage: (message) => {
                    if (message.type === 'event') {
                        events.push(message.event);
                        if (message.event === 'output') {
                            outputs.push(message.body.output);
                        }
                    }
                },
            }),
        });
        let ended = false;
        const terminated = vscode.debug.onDidTerminateDebugSession(() => {
            ended = true;
        });
        const stops = () => events.filter((event) => event === 'stopped').length;
        try {
            assert.ok(await vscode.commands.executeCommand('ikizama.debugFile', uri), 'the debugger did not start');
            await waitFor('the breakpoint', () => stops() === 1);
            const session = vscode.debug.activeDebugSession;
            // Saved: applied (ikizama.debug.applyChangesOnSave).
            const edit = new vscode.WorkspaceEdit();
            const start = positionOf(document, '"hello ');
            edit.replace(uri, new vscode.Range(start, start.translate(0, '"hello '.length)), '"ciao ');
            assert.ok(await vscode.workspace.applyEdit(edit));
            assert.ok(await document.save());
            await waitFor('the changes applied', () => outputs.some((text) => text.includes('Applied the changes: greet.')));
            const trace = await session.customRequest('stackTrace', {threadId: 1});
            assert.strictEqual(trace.stackFrames[0].name, 'greet (old code)');
            assert.strictEqual(trace.stackFrames[0].canRestart, true);
            vscode.debug.removeBreakpoints([breakpoint]);
            await session.customRequest('restartFrame', {frameId: trace.stackFrames[0].id});
            await waitFor('the restarted frame', () => stops() === 2);
            await session.customRequest('continue', {threadId: 1});
            await waitFor('the end of the program', () => ended);
            assert.ok(outputs.includes('ciao ana\n') && outputs.includes('ciao bo\n'), `output: ${outputs}`);
        } finally {
            vscode.debug.removeBreakpoints([breakpoint]);
            tracker.dispose();
            terminated.dispose();
            fs.writeFileSync(uri.fsPath, original);
            await vscode.commands.executeCommand('workbench.action.files.revert');
        }
    },
};

// T54: Format Document through the language server, with the default layout.
async function formatting() {
    const document = await open('unformatted.iki');
    const edits = await vscode.commands.executeCommand('vscode.executeFormatDocumentProvider', document.uri,
                                                       {tabSize: 4, insertSpaces: true});
    assert.ok(edits && edits.length > 0, 'no edit');
    const edit = new vscode.WorkspaceEdit();
    edit.set(document.uri, edits);
    assert.ok(await vscode.workspace.applyEdit(edit));
    try {
        assert.ok(document.getText().includes('fun twice(x : int) : int {\n    return x * 2;\n}\n'), document.getText());
    } finally {
        await vscode.commands.executeCommand('workbench.action.files.revert');
    }
}

// U19: a file of components: no diagnostics with the declarations of the module ui, the members of an object completed
// with their snippets, hover, the rename of a signal with its handler, formatting, the outline of the tree.
async function components() {
    const document = await open('card.ikui');
    assert.strictEqual(document.languageId, 'ikui');
    const symbols = await waitFor('the outline of card.ikui', async () => {
        const found = await vscode.commands.executeCommand('vscode.executeDocumentSymbolProvider', document.uri);
        return found?.length > 0 ? found : null;
    });
    assert.deepStrictEqual(symbols.map((symbol) => symbol.name), ['Card', 'Main']);
    assert.deepStrictEqual(symbols[0].children.map((symbol) => symbol.name), ['title', 'opened', 'caption', 'ui::Area']);
    assert.deepStrictEqual(vscode.languages.getDiagnostics(document.uri), []);

    const list = await vscode.commands.executeCommand('vscode.executeCompletionItemProvider', document.uri,
                                                      positionOf(document, 'title: "One"'));
    const item = (label) => list.items.find((candidate) => (candidate.label.label ?? candidate.label) === label);
    assert.strictEqual(item('onOpened')?.insertText?.value, 'onOpened(${1:times}) { $0 }');
    assert.strictEqual(item('width')?.insertText?.value, 'width: $0;');
    assert.ok(item('Card') && item('ui') && !item('while'), 'the members of an object');

    const hovers = await vscode.commands.executeCommand('vscode.executeHoverProvider', document.uri,
                                                        positionOf(document, 'title: "One"', 1));
    assert.match(hoverText(hovers), /property Card::title : string[^]*The title of the card\./);

    const rename = await vscode.commands.executeCommand('vscode.executeDocumentRenameProvider', document.uri,
                                                        positionOf(document, 'opened(times', 1), 'shown');
    assert.deepStrictEqual(rename.get(document.uri).map((edit) => edit.newText), ['shown', 'shown', 'onShown']);

    const edits = await vscode.commands.executeCommand('vscode.executeFormatDocumentProvider', document.uri,
                                                       {tabSize: 4, insertSpaces: true});
    assert.ok(edits && edits.length > 0, 'no edit');
    const edit = new vscode.WorkspaceEdit();
    edit.set(document.uri, edits);
    assert.ok(await vscode.workspace.applyEdit(edit));
    try {
        assert.match(document.getText(), /^    ui::Text { id: caption; text: title; }$/m);
    } finally {
        await vscode.commands.executeCommand('workbench.action.files.revert');
    }
}

// T54: the Test panel: the tests of tests.iki found by the language server (with their names and namespaces), all of
// them run (one fails on purpose, with the place of the assertion), then one alone.
async function testPanel() {
    const api = await vscode.extensions.getExtension('ikizama.ikizama').activate();
    const controller = api.testController();
    const file = await waitFor('the tests of tests.iki', () => {
        let found = null;
        controller.items.forEach((item) => {
            if (path.basename(item.uri.fsPath) === 'tests.iki' && item.children.size === 3) {
                found = item;
            }
        });
        return found;
    });
    const tests = new Map();
    file.children.forEach((item) => tests.set(item.label, item));
    assert.deepStrictEqual([...tests.keys()].sort(), ['double of three', 'doubles', 'more::zero']);
    assert.strictEqual(tests.get('doubles').range.start.line, 6);

    api.testOutcomes.clear();
    const outcome = (label) => api.testOutcomes.get(tests.get(label).id);
    // The window learns of the tests a moment after the extension made them: until then there is nothing to run.
    await waitFor('the outcomes', async () => {
        await vscode.commands.executeCommand('testing.runAll');
        return [...tests.values()].every((item) => api.testOutcomes.has(item.id));
    });
    assert.strictEqual(outcome('doubles'), 'passed');
    assert.strictEqual(outcome('double of three'), 'failed');
    assert.strictEqual(outcome('more::zero'), 'passed');

    // The test at the cursor: only it runs.
    api.testOutcomes.clear();
    const document = await open('tests.iki');
    const editor = await vscode.window.showTextDocument(document);
    const inside = positionOf(document, 'double(0)');
    editor.selection = new vscode.Selection(inside, inside);
    await vscode.commands.executeCommand('testing.runAtCursor');
    await waitFor('the run of one test', () => api.testOutcomes.size > 0);
    assert.deepStrictEqual([...api.testOutcomes.entries()], [[tests.get('more::zero').id, 'passed']]);
}

// T93: Profile File: the profile of the program is opened, its times are at the end of the lines and follow the edits.
async function profile() {
    const api = await vscode.extensions.getExtension('ikizama.ikizama').activate();
    const {movedLine} = require('../../profile');
    const change = (startLine, startCharacter, endLine, endCharacter, text) => ({
        range: new vscode.Range(startLine, startCharacter, endLine, endCharacter), text,
    });
    assert.strictEqual(movedLine(5, change(2, 0, 2, 0, 'a\nb\n')), 7);
    assert.strictEqual(movedLine(5, change(5, 0, 5, 0, '\n')), 6);
    assert.strictEqual(movedLine(5, change(5, 3, 5, 3, '\n')), 5);
    assert.strictEqual(movedLine(5, change(4, 2, 6, 0, '')), null);
    assert.strictEqual(movedLine(5, change(3, 0, 5, 0, '')), 3);
    assert.strictEqual(movedLine(5, change(7, 0, 8, 0, '')), 5);

    const document = await open('slow.iki');
    await vscode.commands.executeCommand('ikizama.profileFile', document.uri);
    const {profiles} = api;
    assert.ok(profiles.shown().time > 0);
    const lines = profiles.shown().files.get(document.uri.fsPath);
    const entry = (text) => lines.find(({line}) => line === positionOf(document, text).line);
    assert.ok(entry('total = (total').self > 0, 'the time of the loop');
    assert.ok(entry('io::println').total >= entry('total = (total').self, 'the call has the time of the loop');
    assert.ok(entry('time::sleep').wait >= 20000, 'the wait');
    const texts = profiles.decorationsOf(document).map(({options}) => options.renderOptions.after.contentText);
    assert.ok(texts.some((text) => / ms \(\d/.test(text)), `the times: ${texts}`);
    assert.ok(texts.some((text) => /waits \d+\.\d ms/.test(text)), `the wait: ${texts}`);
    const tab = await waitFor('the profile in its viewer', () => vscode.window.tabGroups.all.flatMap((group) => group.tabs)
        .find((candidate) => candidate.input?.uri?.fsPath.endsWith('.cpuprofile')));
    assert.match(tab.label, /^slow\.iki /);

    // A line added above: the times go down with their lines.
    const loop = entry('total = (total').line;
    const editor = await vscode.window.showTextDocument(document, vscode.ViewColumn.One);
    await editor.edit((edit) => edit.insert(new vscode.Position(0, 0), '// First.\n'));
    await waitFor('the times to move', () => profiles.shown().files.get(document.uri.fsPath)
        .some(({line, self}) => line === loop + 1 && self > 0));
    await vscode.commands.executeCommand('workbench.action.files.revert');

    // Hidden, then read again from the file.
    await vscode.commands.executeCommand('ikizama.hideProfileTimes');
    assert.deepStrictEqual(profiles.decorationsOf(document), []);
    await vscode.commands.executeCommand('ikizama.showProfileTimes', tab.input.uri);
    assert.ok(profiles.decorationsOf(document).length > 0);
    await vscode.commands.executeCommand('ikizama.hideProfileTimes');

    // T94: the panel, with the time and the memory; opened again from one of the two files.
    const panel = api.profilePanel;
    const whole = ['Time by function', 'Time by line', 'Memory by line', 'Memory by function', 'Memory by type'];
    await waitFor('the panel of the profile', () => panel.drawn?.ended && panel.drawn.points > 0);
    assert.deepStrictEqual(panel.drawn.tabs, whole);
    assert.ok(panel.drawn.rows > 0);
    const memoryFile = tab.input.uri.fsPath.replace(/cpuprofile$/, 'heapprofile');
    assert.ok(fs.existsSync(memoryFile));
    assert.ok(!fs.existsSync(memoryFile.replace(/heapprofile$/, 'live')), 'the lines of the running program are left');
    await vscode.commands.executeCommand('ikizama.openProfile', vscode.Uri.file(memoryFile));
    await waitFor('the panel again', () => panel.drawn?.ended && panel.drawn.tabs.length === whole.length);
    await vscode.window.tabGroups.close(tab);

    // While a program runs: the lines appended to its file, also one written in two times.
    const live = path.join(os.tmpdir(), `ikizama-${process.pid}.live`);
    const line = (time) => JSON.stringify({
        version: 1, files: [{name: 'è.iki', path: '/è.iki'}],
        time: {time: 5000, waiting: 0, lines: [], functions: [{name: 'f', kind: 'function', file: 0, line: 1, self: 5000, total: 5000}]},
        memory: {duration: time, allocated: 10, peak: 10, lines: [], types: [{type: 'string', allocated: 10, peak: 10, end: 10}]},
        points: {time: [time], bytes: [10], most: [10], allocated: [10], collector: [0], pause: [0], cycles: [0]},
    }) + '\n';
    panel.start('running.iki');
    const following = panel.follow(live);
    const second = Buffer.from(line(50000));
    const cut = second.indexOf(0xc3) + 1;
    fs.writeFileSync(live, Buffer.concat([Buffer.from(line(0)), second.subarray(0, cut)]));
    await waitFor('the first line', () => panel.drawn?.points === 1);
    assert.deepStrictEqual(panel.drawn.tabs, ['Time by function', 'Time by line', 'Memory by line', 'Memory by type']);
    fs.appendFileSync(live, second.subarray(cut));
    await waitFor('the second line', () => panel.drawn?.points === 2);
    following.stop();
    assert.ok(!fs.existsSync(live));

    // A program that is debugged: its objects while it is paused, its whole memory at the end.
    const breakpoint = new vscode.SourceBreakpoint(new vscode.Location(document.uri, positionOf(document, 'time::sleep')));
    vscode.debug.addBreakpoints([breakpoint]);
    try {
        assert.ok(await vscode.commands.executeCommand('ikizama.debugFile', document.uri));
        await waitFor('the breakpoint', () => vscode.debug.activeStackItem);
        await vscode.commands.executeCommand('ikizama.showMemory');
        await waitFor('the objects in use', () => panel.drawn?.tabs.includes('Objects in use'));
        await vscode.commands.executeCommand('workbench.action.debug.continue');
        await waitFor('the memory of the debugged program', () => panel.drawn?.ended && panel.drawn.tabs.includes('Memory by function'));
    } finally {
        vscode.debug.removeBreakpoints([breakpoint]);
    }
    await vscode.window.tabGroups.close(vscode.window.tabGroups.all.flatMap((group) => group.tabs)
        .filter((candidate) => candidate.label === 'Ikizama Profile'));
}

// T77c: a project (workspace/project): the executable of the status bar, the tasks of the targets, a definition in the
// source of a library, F5 on the target with a breakpoint in the library, the tests.
async function project() {
    const api = await vscode.extensions.getExtension('ikizama.ikizama').activate();
    const {projects} = api;
    const root = path.join(workspace, 'project');
    const build = path.join(root, 'build');
    fs.rmSync(build, {recursive: true, force: true});
    try {
        const main = await open('project/main.iki');
        const found = await waitFor('the project', () => projects.projectOf(main.uri.fsPath));
        assert.strictEqual(found.name, 'drawing');
        assert.deepStrictEqual(found.targets.map((target) => target.name), ['colors', 'shapes', 'app', 'tests']);
        assert.match(projects.status.text, /drawing: app/);

        // From the sources: nothing is built yet.
        const locations = await waitFor('the definition in the library', async () => {
            const result = await vscode.commands.executeCommand(
                'vscode.executeDefinitionProvider', main.uri, positionOf(main, 'squareArea', 1));
            return result.length > 0 ? result : null;
        });
        assert.strictEqual(path.basename((locations[0].targetUri ?? locations[0].uri).fsPath), 'square.iki');
        assert.deepStrictEqual(vscode.languages.getDiagnostics(main.uri), []);

        // The tasks: `build app` compiles it with its libraries.
        const tasks = await vscode.tasks.fetchTasks({type: 'ikizama'});
        const names = tasks.map((task) => task.name);
        for (const name of ['build all', 'build shapes', 'build app', 'run app', 'test tests']) {
            assert.ok(names.includes(name), `the task ${name}: ${names}`);
        }
        const run = async (name) => {
            const codes = [];
            const listener = vscode.tasks.onDidEndTaskProcess((event) => event.execution.task.name === name &&
                                                                         codes.push(event.exitCode));
            await vscode.tasks.executeTask(tasks.find((task) => task.name === name));
            await waitFor(`the task ${name}`, () => codes.length > 0);
            listener.dispose();
            return codes[0];
        };
        assert.strictEqual(await run('build app'), 0);
        assert.ok(fs.existsSync(path.join(build, 'bin', 'app.ikb')));
        assert.strictEqual(await run('run app'), 0);
        assert.strictEqual(await run('test tests'), 0);

        // T93: the profile of the executable, with the lines of its libraries.
        await projects.profile(found, projects.targetOf(main.uri.fsPath, 'executable').target);
        assert.ok(api.profiles.shown(), 'no profile of the executable');
        await vscode.commands.executeCommand('ikizama.hideProfileTimes');

        // T85: the limits of the settings, only for the programs run.
        const configuration = vscode.workspace.getConfiguration('ikizama');
        const limits = {'run.maxSteps': 1000000, 'run.maxMemory': '64M', 'run.timeout': 0.5};
        try {
            for (const [name, value] of Object.entries(limits)) {
                await configuration.update(name, value, vscode.ConfigurationTarget.Global);
            }
            const limited = await vscode.tasks.fetchTasks({type: 'ikizama'});
            const limitsOf = (name) => limited.find((task) => task.name === name).execution.args.filter(
                (argument) => /^--(max-|timeout)/.test(argument));
            assert.deepStrictEqual(limitsOf('run app'), ['--max-steps=1000000', '--max-memory=64M', '--timeout=0.5']);
            assert.deepStrictEqual(limitsOf('build app'), []);
        } finally {
            for (const name of Object.keys(limits)) {
                await configuration.update(name, undefined, vscode.ConfigurationTarget.Global);
            }
        }

        // F5 (without a launch.json) on a file of a library: the executable of the status bar, built again.
        fs.rmSync(build, {recursive: true, force: true});
        const square = await open('project/shapes/square.iki');
        const line = positionOf(square, 'return this.side').line;
        const breakpoint = new vscode.SourceBreakpoint(new vscode.Location(square.uri, new vscode.Position(line, 0)));
        vscode.debug.addBreakpoints([breakpoint]);
        const events = [];
        const tracker = vscode.debug.registerDebugAdapterTrackerFactory('ikizama', {
            createDebugAdapterTracker: () => ({
                onDidSendMessage: (message) => message.type === 'event' && events.push(message.event),
            }),
        });
        let ended = false;
        const terminated = vscode.debug.onDidTerminateDebugSession(() => {
            ended = true;
        });
        try {
            await vscode.commands.executeCommand('workbench.action.debug.start');
            await waitFor('the breakpoint in the library', () => events.includes('stopped'));
            const session = vscode.debug.activeDebugSession;
            assert.strictEqual(session.configuration.target, 'app');
            const trace = await session.customRequest('stackTrace', {threadId: 1});
            assert.strictEqual(trace.stackFrames[0].line, line + 1);
            assert.strictEqual(path.basename(trace.stackFrames[0].source.path), 'square.iki');
            vscode.debug.removeBreakpoints([breakpoint]);
            await session.customRequest('continue', {threadId: 1});
            await waitFor('the end of the program', () => ended);
        } finally {
            vscode.debug.removeBreakpoints([breakpoint]);
            tracker.dispose();
            terminated.dispose();
        }

        // The Test panel builds the libraries of the test.
        fs.rmSync(build, {recursive: true, force: true});
        const file = uriOf('project/tests/area.iki').toString();
        const item = await waitFor('the test of the project', () => api.testController().items.get(file)?.children.get(`${file}#area`));
        await open('project/tests/area.iki');
        const editor = vscode.window.activeTextEditor;
        const inside = positionOf(editor.document, 'assert');
        editor.selection = new vscode.Selection(inside, inside);
        await vscode.commands.executeCommand('testing.runAtCursor');
        await waitFor('the outcome of the test', () => api.testOutcomes.has(item.id));
        assert.strictEqual(api.testOutcomes.get(item.id), 'passed');
    } finally {
        fs.rmSync(build, {recursive: true, force: true});
    }
}

tests.formatting = formatting;
tests.profile = profile;
tests.project = project;
tests.testPanel = testPanel;
tests.components = components;

// T54: with the tools bundled in the extension (bin/ikizama-dev of a platform package) and no setting: the language
// server, the tests and the debugger are ikizama-dev.
const bundled = {
    async bundledTools() {
        const extension = vscode.extensions.getExtension('ikizama.ikizama');
        await open('main.iki');
        const api = await extension.activate();
        assert.ok(api.bundledTool(), 'no bundled tool');
        await waitFor('the language server', () => api.languageServerRunning());
    },
    hover: tests.hover,
    testPanel,
    debugger: tests.debugger,
};

// Without ikizama-lsp: the extension is active, its commands are there, the server is not running.
const withoutServer = {
    async extensionWorksWithoutTheServer() {
        const extension = vscode.extensions.getExtension('ikizama.ikizama');
        await open('main.iki');
        const api = await extension.activate();
        assert.strictEqual(api.languageServerRunning(), false);
        assert.match(api.languageServerProblem(), /^not found: /);
        const commands = await vscode.commands.getCommands(true);
        for (const command of ['ikizama.buildProject', 'ikizama.runTarget', 'ikizama.debugTarget', 'ikizama.selectTarget',
                               'ikizama.runFile', 'ikizama.debugFile', 'ikizama.compileFile', 'ikizama.restartLanguageServer',
                               'ikizama.applyChanges']) {
            assert.ok(commands.includes(command), command);
        }
        const document = await open('main.iki');
        assert.strictEqual(document.languageId, 'ikizama');
    },
};

// U32: with ikizama-gui (the setting ikizama.gui.path, headless): the preview of the components follows the editor.
const gui = {
    async preview() {
        const extension = vscode.extensions.getExtension('ikizama.ikizama');
        const document = await open('preview.ikui');
        const api = await extension.activate();
        const preview = api.preview;
        const tree = async () => (await preview.process.request('preview/tree', {})).tree;
        assert.ok(await vscode.commands.executeCommand('ikizama.preview'));
        const started = await waitFor('the preview', () => preview.reloaded);
        assert.strictEqual(started.kind, 'started', JSON.stringify(started));
        assert.strictEqual(started.shown, 'Main');
        assert.deepStrictEqual(started.components.map((component) => component.name), ['Card', 'TwoCards', 'Main']);
        assert.strictEqual(started.components[1].preview.name, 'Two cards');
        assert.match(await tree(), /"One"/);

        // Typed, not saved: the preview follows the text of the editor.
        const editor = await vscode.window.showTextDocument(document);
        const one = positionOf(document, '"One"', 1);
        await editor.edit((edit) => edit.replace(new vscode.Range(one, one.translate(0, 3)), 'Two'));
        await waitFor('the text of the editor in the preview', async () => /"Two"/.test(await tree()));
        assert.ok(document.isDirty);

        // The cursor in a card: its object in the preview.
        const card = positionOf(document, 'Card { title: "Two"', 2);
        editor.selection = new vscode.Selection(card, card);
        const selected = await waitFor('the selection in the preview', () => preview.lastSelect);
        assert.strictEqual(selected.path, 'Main/Card');
        assert.strictEqual(selected.items.length, 1);
        assert.strictEqual(selected.items[0].rect.width, 160);

        // An object chosen in the preview: its place in the editor.
        const picked = await preview.process.request('preview/pick', {x: 10, y: 10});
        assert.strictEqual(picked.path, 'Main/Card');
        await preview.reveal(picked);
        assert.strictEqual(vscode.window.activeTextEditor.selection.active.line, card.line);
        assert.strictEqual(vscode.window.activeTextEditor.selection.active.character, 4);

        // Another component, design mode, the appearance.
        await vscode.commands.executeCommand('ikizama.previewComponent', 'TwoCards');
        await waitFor('the preview of TwoCards', () => preview.reloaded.shown === 'TwoCards' && preview.reloaded);
        assert.match(await tree(), /"A title much too long"/);
        await vscode.commands.executeCommand('ikizama.previewDesign');
        await waitFor('design mode', () => preview.reloaded.design);
        const appearance = await vscode.commands.executeCommand('ikizama.previewAppearance', 'compact');
        assert.match(appearance.appearance, /dark compact/);

        // Closed: the process ends.
        const process = preview.process;
        await vscode.commands.executeCommand('ikizama.stopPreview');
        assert.strictEqual(await process.finished, 0);
        assert.strictEqual(preview.running(), false);
        await vscode.commands.executeCommand('workbench.action.files.revert');
    },
};

// U37: Profile File on an application of the GUI: its frames in the panel while it runs and at the end, the slow ones with
// what made them slow, the times beside the lines.
gui.profile = async function () {
    const document = await open('frames.ikui');
    const api = await vscode.extensions.getExtension('ikizama.ikizama').activate();
    const panel = api.profilePanel;
    const profiled = vscode.commands.executeCommand('ikizama.profileFile', document.uri);
    await waitFor('the frames of the running application', () => panel.drawn && !panel.drawn.ended && panel.drawn.frames > 0);
    await profiled;
    await waitFor('the whole profile', () => panel.drawn?.ended);
    assert.ok(panel.drawn.frames >= 100, `${panel.drawn.frames} frames`);
    assert.ok(panel.drawn.slow >= 100, `${panel.drawn.slow} slow frames`);
    assert.strictEqual(panel.drawn.tabs[0], 'Slow frames');
    assert.ok(panel.drawn.rows > 0);
    const {frames} = panel.messages.at(-1).cpu;
    const [work] = frames.slow.at(-1).work;
    assert.strictEqual(work.kind, 'binding');
    assert.strictEqual(work.name, 'Text.text');
    assert.strictEqual(work.path, document.uri.fsPath);
    assert.strictEqual(work.line, positionOf(document, 'text: slow').line + 1);
    const lines = api.profiles.shown().files.get(document.uri.fsPath);
    assert.ok(lines.find(({line}) => line === positionOf(document, 'time::sleep(').line).wait >= 1e6, 'the wait');
    await vscode.commands.executeCommand('ikizama.hideProfileTimes');
    await vscode.commands.executeCommand('workbench.action.closeAllEditors');
};

// U36: the visual editor, with the preview in design mode (headless) and the language server: the Structure, the selection
// from the Structure and from a click in the preview, a class of the palette inserted into the selection, an object moved
// onto another in the Structure, a property changed from the panel, a handler made, a deletion, the undo of the editor, a
// change by hand; every time the text, and the textual tree of the preview.
async function designerTest() {
    const extension = vscode.extensions.getExtension('ikizama.ikizama');
    const document = await open('designer.ikui');
    const original = document.getText();
    const api = await extension.activate();
    const {preview, designer} = api;
    await waitFor('the language server', () => api.languageServerRunning());
    const tree = async () => (await preview.process.request('preview/tree', {})).tree;
    const pointer = (kind, x, y) => preview.process.request('preview/pointer', {kind, x, y});
    const textChanged = (what, test) => waitFor(what, () => test(document.getText()));
    try {
        assert.ok(await vscode.commands.executeCommand('ikizama.openDesigner'));
        await waitFor('the preview in design mode', () => preview.reloaded?.design);
        await waitFor('the objects of the file', () => designer.model);
        assert.deepStrictEqual(designer.structureChildren(), ['Main']);
        assert.deepStrictEqual(designer.structureChildren('Main'), ['Main/Column', 'Main/Rectangle']);
        assert.deepStrictEqual(designer.structureChildren('Main/Column'), ['Main/Column/Text', 'Main/Column/Text#2']);
        const palette = designer.paletteItems.map((item) => item.name);
        assert.ok(palette.includes('ui::Rectangle') && palette.includes('controls::Button'), palette.join(' '));

        // From the Structure: the panel shows its properties, the editor its line.
        await designer.select(['Main/Column/Text#2'], 'structure');
        await waitFor('the properties of the second text', () => designer.properties.shown?.object === 'Main/Column/Text#2');
        assert.strictEqual(vscode.window.activeTextEditor.selection.active.line, 12);
        const text = designer.properties.shown.properties.find((property) => property.name === 'text');
        assert.strictEqual(text.value.text, '"Second"');

        // From the preview: a click selects the rectangle.
        const {items} = await preview.process.request('preview/select', {file: document.uri.fsPath, paths: ['Main/Rectangle']});
        const {rect} = items[0];
        await pointer('press', rect.x + rect.width / 2, rect.y + rect.height / 2);
        await pointer('release', rect.x + rect.width / 2, rect.y + rect.height / 2);
        await waitFor('the rectangle selected', () => designer.selection[0] === 'Main/Rectangle');

        // A class of the palette into the column selected.
        await designer.select(['Main/Column'], 'structure');
        await vscode.commands.executeCommand('ikizama.designer.insert', {name: 'ui::Text'});
        await textChanged('the text inserted', (current) => /"Second"; \}\n        ui::Text \{ \}\n    \}/.test(current));
        await waitFor('the new text in the preview', async () => (await tree()).split('Text').length - 1 >= 3);

        // The rectangle moved into the column, as dropped onto it in the Structure: one undo.
        const moved = new vscode.DataTransfer();
        moved.set('application/vnd.code.tree.ikizama.designer.structure', new vscode.DataTransferItem(['Main/Rectangle']));
        const beforeMove = document.getText();
        await designer.dropOnStructure('Main/Column', moved);
        await textChanged('the rectangle in the column', (current) => /ui::Text \{ \}\n        ui::Rectangle \{/.test(current));
        await vscode.commands.executeCommand('ikizama.designer.undo');
        await textChanged('the move undone', (current) => current === beforeMove);

        // A property from the panel.
        await designer.select(['Main/Column/Text'], 'structure');
        await waitFor('the properties', () => designer.properties.shown?.object === 'Main/Column/Text');
        await designer.fromProperties({type: 'set', name: 'text', value: '"Hello"'});
        await textChanged('the text changed', (current) => /ui::Text \{ text: "Hello"; \}/.test(current));
        await waitFor('the preview follows', async () => /"Hello"/.test(await tree()));

        // A handler: made, with the cursor in it.
        const handler = await designer.handler('onCompleted', ['Main']);
        assert.ok(handler, 'no handler');
        assert.match(document.getText(), /\n    onCompleted \{ \}\n/);
        assert.strictEqual(vscode.window.activeTextEditor.document.lineAt(
            vscode.window.activeTextEditor.selection.active.line).text.trim(), 'onCompleted { }');

        // Deleted from the Structure, then the deletion undone.
        const before = document.getText();
        await vscode.commands.executeCommand('ikizama.designer.delete', 'Main/Rectangle');
        await textChanged('the rectangle deleted', (current) => !current.includes('ui::Rectangle'));
        await vscode.commands.executeCommand('ikizama.designer.undo');
        await textChanged('the deletion undone', (current) => current === before);

        // A change by hand: the Structure follows.
        const editor = await vscode.window.showTextDocument(document);
        const hello = positionOf(document, '"Hello"', 1);
        await editor.edit((edit) => edit.replace(new vscode.Range(hello, hello.translate(0, 5)), 'Primo'));
        await waitFor('the Structure follows the text', () => designer.structureItem('Main/Column/Text').description === '"Primo"');
        assert.deepStrictEqual(designer.refusals, []);
    } finally {
        await vscode.commands.executeCommand('ikizama.designer.close');
        const editor = await vscode.window.showTextDocument(document);
        await editor.edit((edit) => edit.replace(new vscode.Range(0, 0, document.lineCount, 0), original));
        await document.save();
    }
}
gui.designer = designerTest;

async function run() {
    const suite = {withoutServer, bundled, gui}[process.env.IKIZAMA_TEST_SUITE] ?? tests;
    for (const [name, test] of Object.entries(suite)) {
        try {
            await test();
            console.log(`ok   ${name}`);
        } catch (error) {
            console.log(`FAIL ${name}: ${error.stack || error}`);
            throw error;
        }
    }
}

module.exports = {run};
