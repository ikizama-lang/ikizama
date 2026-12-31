// U32: the preview of the components (`ikizama-gui --preview --stdio`, docs/tools.md of the GUI "The preview"): a
// window next to the editor that shows a component of the file and follows the text of the editors as it is typed, not
// saved. The cursor in a component shows its object in the preview; Alt+click on an item in the preview (a click in
// design mode) shows its object in the editor. Design mode runs nothing of the logic of the component (the visual
// editor shows it so).
//
// The protocol is JSON-RPC 2.0 framed as LSP (Content-Length) on the stdin and stdout of ikizama-gui: requests
// `preview/show`, `preview/design`, `preview/appearance`, `preview/select`, ..., notifications `preview/setText` from the
// extension, `preview/reloaded` and `preview/selected` from the preview.
'use strict';

const vscode = require('vscode');
const childProcess = require('child_process');
const path = require('path');

// The words of the appearance offered by "Change the Appearance of the Preview" (window/appearance.h of the GUI).
const APPEARANCES = [
    ['light', 'Light colors'],
    ['dark', 'Dark colors'],
    ['system', 'The colors of the system'],
    ['compact', 'Compact density'],
    ['normal', 'Normal density'],
    ['touch', 'Touch density (larger, for the fingers)'],
    ['high-contrast', 'High contrast'],
    ['normal-contrast', 'Normal contrast'],
];

// A running preview: the process and its side of the protocol.
class PreviewProcess {
    constructor(command, args, cwd, file, output) {
        this.file = file;
        this.output = output;
        this.pending = new Map();
        this.nextId = 1;
        this.buffer = Buffer.alloc(0);
        this.listeners = [];
        this.exited = false;
        this.child = childProcess.spawn(command, args, {cwd, stdio: ['pipe', 'pipe', 'pipe']});
        this.child.stdout.on('data', (data) => this.received(data));
        this.child.stderr.on('data', (data) => output.append(data.toString()));
        this.child.stdin.on('error', () => {});
        this.finished = new Promise((resolve) => {
            this.child.on('error', (error) => {
                output.appendLine(`cannot start ${command}: ${error.message}`);
                this.ended(-1);
                resolve(-1);
            });
            this.child.on('exit', (code) => {
                this.ended(code);
                resolve(code);
            });
        });
    }

    ended(code) {
        if (this.exited) {
            return;
        }
        this.exited = true;
        this.exitCode = code;
        for (const {reject} of this.pending.values()) {
            reject(new Error('the preview has ended'));
        }
        this.pending.clear();
    }

    received(data) {
        this.buffer = Buffer.concat([this.buffer, data]);
        for (;;) {
            const end = this.buffer.indexOf('\r\n\r\n');
            if (end < 0) {
                return;
            }
            const match = /Content-Length:\s*(\d+)/i.exec(this.buffer.subarray(0, end).toString('ascii'));
            if (!match) {
                this.buffer = this.buffer.subarray(end + 4);
                continue;
            }
            const length = Number(match[1]);
            if (this.buffer.length < end + 4 + length) {
                return;
            }
            const body = this.buffer.subarray(end + 4, end + 4 + length).toString('utf8');
            this.buffer = this.buffer.subarray(end + 4 + length);
            let message;
            try {
                message = JSON.parse(body);
            } catch (error) {
                this.output.appendLine(`the preview sent a message that is not JSON: ${error.message}`);
                continue;
            }
            this.dispatch(message);
        }
    }

    dispatch(message) {
        if (message.id !== undefined && !message.method) {
            const waiting = this.pending.get(message.id);
            this.pending.delete(message.id);
            if (waiting) {
                if (message.error) {
                    waiting.reject(new Error(message.error.message));
                }
                else {
                    waiting.resolve(message.result);
                }
            }
            return;
        }
        for (const listener of this.listeners) {
            listener(message.method, message.params ?? {});
        }
    }

    write(message) {
        if (this.exited) {
            return;
        }
        const body = Buffer.from(JSON.stringify({jsonrpc: '2.0', ...message}), 'utf8');
        this.child.stdin.write(`Content-Length: ${body.length}\r\n\r\n`);
        this.child.stdin.write(body);
    }

    request(method, params = {}) {
        if (this.exited) {
            return Promise.reject(new Error('the preview has ended'));
        }
        const id = this.nextId++;
        return new Promise((resolve, reject) => {
            this.pending.set(id, {resolve, reject});
            this.write({id, method, params});
        });
    }

    notify(method, params = {}) {
        this.write({method, params});
    }

    onNotification(listener) {
        this.listeners.push(listener);
    }

    // The end of its input ends it; killed if it does not go.
    async stop() {
        if (this.exited) {
            return;
        }
        this.child.stdin.end();
        const timeout = new Promise((resolve) => setTimeout(() => resolve('timeout'), 3000));
        if ((await Promise.race([this.finished, timeout])) === 'timeout') {
            this.child.kill();
        }
    }
}

// The preview of the extension: one at a time, for the file of the editor where it was asked.
class Preview {
    constructor(helpers) {
        this.helpers = helpers;
        this.process = null;
        this.output = vscode.window.createOutputChannel('Ikizama Preview');
        this.status = vscode.window.createStatusBarItem(vscode.StatusBarAlignment.Left, 50);
        this.status.command = 'ikizama.previewComponent';
        // What the preview told last (preview/reloaded), the objects it selected (for the tests).
        this.reloaded = null;
        this.reloads = [];
        this.selections = [];
        this.lastSelect = null;
        this.timers = new Map();
        // The selection of the editor changed by the preview: not sent back.
        this.revealing = false;
        // U36: who else hears the notifications (the visual editor), whatever the process.
        this.listeners = [];
    }

    onNotification(listener) {
        this.listeners.push(listener);
    }

    running() {
        return this.process !== null && !this.process.exited;
    }

    // U36: {design: true} starts it in design mode (the visual editor), or turns it on.
    async start(uri, {design = false} = {}) {
        const document = uri ? await vscode.workspace.openTextDocument(uri) : vscode.window.activeTextEditor?.document;
        if (!this.helpers.isSource(document) || document.isUntitled) {
            vscode.window.showErrorMessage('Ikizama: open a saved .ikui file (or a program that imports `ui`) first.');
            return false;
        }
        const gui = this.helpers.resolveGui();
        if (!gui) {
            vscode.window.showErrorMessage('Ikizama: `ikizama-gui` was not found: it shows the preview of the components. ' +
                                           'Set `ikizama.gui.path` (or `ikizama.toolsPath`), or add it to the PATH.');
            return false;
        }
        const file = document.uri.fsPath;
        if (this.running() && this.process.file === file) {
            if (design && this.reloaded && !this.reloaded.design) {
                await this.request('preview/design', {enabled: true});
            }
            return true;
        }
        await this.stop();
        const settings = this.helpers.settings();
        const args = ['--preview', '--stdio', ...(design ? ['--design'] : []), ...this.helpers.libraryPathArguments(file),
                      ...settings.get('permissions', []), ...settings.get('preview.arguments', []),
                      path.basename(file)];
        this.output.appendLine(`${gui} ${args.join(' ')}`);
        const process = new PreviewProcess(gui, args, path.dirname(file), file, this.output);
        this.process = process;
        this.reloaded = null;
        process.onNotification((method, params) => this.notified(method, params));
        process.finished.then((code) => {
            if (this.process === process) {
                this.process = null;
                this.status.hide();
                vscode.commands.executeCommand('setContext', 'ikizama.previewRunning', false);
                if (code !== 0 && code !== null) {
                    this.output.appendLine(`the preview ended with the code ${code}`);
                }
            }
        });
        vscode.commands.executeCommand('setContext', 'ikizama.previewRunning', true);
        this.status.text = '$(sync~spin) Preview';
        this.status.tooltip = `The preview of ${path.basename(file)} starts`;
        this.status.show();
        // The texts of the editors that are not saved.
        for (const open of vscode.workspace.textDocuments) {
            if (this.helpers.isSource(open) && open.isDirty && open.uri.scheme === 'file') {
                process.notify('preview/setText', {file: open.uri.fsPath, text: open.getText()});
            }
        }
        return true;
    }

    async stop() {
        const process = this.process;
        this.process = null;
        this.status.hide();
        vscode.commands.executeCommand('setContext', 'ikizama.previewRunning', false);
        if (process) {
            await process.stop();
        }
    }

    notified(method, params) {
        if (method === 'preview/reloaded') {
            this.reloaded = params;
            this.reloads.push(params);
            const shown = params.shown ?? 'nothing';
            const failed = params.kind === 'failed';
            this.status.text = `${failed ? '$(error)' : '$(eye)'} ${shown}${params.design ? ' (design)' : ''}`;
            this.status.tooltip = failed ? 'The preview does not compile: it shows what it showed before (see the ' +
                                               'output "Ikizama Preview"). Click to show another component.'
                                         : `The preview of ${path.basename(params.file ?? '')}: ${shown}. ` +
                                               'Click to show another component.';
            if (failed && params.errors) {
                this.output.appendLine(params.errors);
            }
        }
        else if (method === 'preview/selected') {
            this.selections.push(params.object ?? null);
            if (params.object) {
                // In design mode the focus stays where it is (the views of the visual editor).
                this.reveal(params.object, {preserveFocus: Boolean(this.reloaded?.design)});
            }
        }
        for (const listener of this.listeners) {
            listener(method, params);
        }
    }

    // The object of the preview in its editor, selected.
    async reveal(object, {preserveFocus = false} = {}) {
        const uri = vscode.Uri.file(object.file);
        const start = new vscode.Position(object.line, object.character);
        const end = object.end ? new vscode.Position(object.end.line, object.end.character) : start;
        this.revealing = true;
        try {
            const document = await vscode.workspace.openTextDocument(uri);
            const shown = vscode.window.visibleTextEditors.find((editor) => editor.document === document);
            const editor = await vscode.window.showTextDocument(
                document, {preview: false, preserveFocus, viewColumn: shown?.viewColumn});
            editor.selection = new vscode.Selection(start, start);
            editor.revealRange(new vscode.Range(start, end), vscode.TextEditorRevealType.InCenterIfOutsideViewport);
        } finally {
            setTimeout(() => (this.revealing = false), 300);
        }
        return true;
    }

    // After a pause of the typing (each document on its own).
    later(key, delay, action) {
        clearTimeout(this.timers.get(key));
        this.timers.set(key, setTimeout(() => {
            this.timers.delete(key);
            action();
        }, delay));
    }

    changed(document) {
        if (!this.running() || !this.helpers.isSource(document) || document.uri.scheme !== 'file') {
            return;
        }
        this.later(document.uri.toString(), 150, () => {
            if (this.running()) {
                this.process.notify('preview/setText', {file: document.uri.fsPath, text: document.getText()});
            }
        });
    }

    // U36: the text of a document at once (after a change of the visual editor), not after the pause of the typing.
    flush(document) {
        if (!this.running() || !this.helpers.isSource(document) || document.uri.scheme !== 'file') {
            return;
        }
        clearTimeout(this.timers.get(document.uri.toString()));
        this.timers.delete(document.uri.toString());
        this.process.notify('preview/setText',
                            {file: document.uri.fsPath, text: document.isDirty ? document.getText() : null});
    }

    // Saved or closed: the text of the file again.
    released(document) {
        if (!this.running() || !this.helpers.isSource(document) || document.uri.scheme !== 'file') {
            return;
        }
        clearTimeout(this.timers.get(document.uri.toString()));
        this.process.notify('preview/setText', {file: document.uri.fsPath, text: null});
    }

    selectionChanged(event) {
        const document = event.textEditor.document;
        if (!this.running() || this.revealing || !this.helpers.isSource(document) || document.uri.scheme !== 'file') {
            return;
        }
        const position = event.selections[0]?.active;
        if (!position) {
            return;
        }
        this.later('selection', 150, async () => {
            if (!this.running()) {
                return;
            }
            try {
                this.lastSelect = await this.process.request(
                    'preview/select', {file: document.uri.fsPath, line: position.line, character: position.character});
            } catch (error) {
                this.output.appendLine(`preview/select: ${error.message}`);
            }
        });
    }

    async request(method, params) {
        if (!this.running()) {
            vscode.window.showErrorMessage('Ikizama: no preview is open (Ikizama: Preview Component).');
            return undefined;
        }
        try {
            return await this.process.request(method, params);
        } catch (error) {
            vscode.window.showErrorMessage(`Ikizama: ${error.message}`);
            return undefined;
        }
    }

    // Another component: the one given (a name, or null for the one of the file), else chosen from those of the file.
    async chooseComponent(component) {
        if (!this.running() && !(await this.start())) {
            return undefined;
        }
        if (component === undefined) {
            const components = (this.reloaded?.components ?? []).filter((entry) => entry.base);
            const items = [{label: '$(file) The component of the file', description: 'its last exported one', name: null},
                           ...components.map((entry) => ({
                               label: entry.preview ? `$(eye) ${entry.name}` : entry.name,
                               description: [entry.preview?.name, entry.preview?.appearance, entry.base]
                                                .filter(Boolean).join(' · '),
                               name: entry.name,
                           }))];
            const picked = await vscode.window.showQuickPick(items, {placeHolder: 'The component to preview'});
            if (!picked) {
                return undefined;
            }
            component = picked.name;
        }
        return this.request('preview/show', {component});
    }

    async toggleDesign() {
        if (!this.running() && !(await this.start())) {
            return undefined;
        }
        return this.request('preview/design', {enabled: !this.reloaded?.design});
    }

    async changeAppearance(words) {
        if (!this.running()) {
            return this.request('preview/appearance', {});
        }
        if (words === undefined) {
            const picked = await vscode.window.showQuickPick(
                APPEARANCES.map(([label, description]) => ({label, description})),
                {placeHolder: 'How the application looks in the preview', canPickMany: true});
            if (!picked || picked.length === 0) {
                return undefined;
            }
            words = picked.map((item) => item.label).join(' ');
        }
        const result = await this.request('preview/appearance', {appearance: words});
        if (result) {
            vscode.window.setStatusBarMessage(`Ikizama: the preview is ${result.appearance}`, 5000);
        }
        return result;
    }

    dispose() {
        this.status.dispose();
        this.output.dispose();
        return this.stop();
    }
}

// The commands and the events of the preview; the object for the tests.
function setUpPreview(context, helpers) {
    const preview = new Preview(helpers);
    context.subscriptions.push(
        vscode.commands.registerCommand('ikizama.preview', (uri) => preview.start(uri)),
        vscode.commands.registerCommand('ikizama.previewComponent', (component) => preview.chooseComponent(component)),
        vscode.commands.registerCommand('ikizama.previewDesign', () => preview.toggleDesign()),
        vscode.commands.registerCommand('ikizama.previewAppearance', (words) => preview.changeAppearance(words)),
        vscode.commands.registerCommand('ikizama.stopPreview', () => preview.stop()),
        vscode.workspace.onDidChangeTextDocument((event) => event.contentChanges.length > 0 &&
                                                            preview.changed(event.document)),
        vscode.workspace.onDidSaveTextDocument((document) => preview.released(document)),
        vscode.workspace.onDidCloseTextDocument((document) => preview.released(document)),
        vscode.window.onDidChangeTextEditorSelection((event) => preview.selectionChanged(event)),
        {dispose: () => preview.dispose()});
    return preview;
}

module.exports = {setUpPreview};
