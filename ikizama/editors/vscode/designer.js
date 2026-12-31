// U36 (DU15): the visual editor of the components (gui/docs/designer.md, the GUI guide "The visual editor"). The views of
// the container "Ikizama Designer" are the Structure of the file (its objects, a tree view), the Palette (the classes that
// can be objects, a tree view: inserted into the object selected, or dragged onto the Structure) and the Properties of the
// object selected (a webview). The preview of U32 in design mode (`ikizama-gui --preview --design --stdio`, a window of its
// own next to VS Code) shows the component, and a click there selects an object; nothing is edited in it. The file `.ikui` is the only source: every action
// is an operation of the language server (`ikui/designer/apply`), which answers with the change of the text, applied as an
// edit of the editor (its undo); the preview and the views follow the text.
'use strict';

const vscode = require('vscode');
const path = require('path');

const STRUCTURE_MIME = 'application/vnd.code.tree.ikizama.designer.structure';
const PALETTE_MIME = 'application/vnd.code.tree.ikizama.designer.palette';

// The classes offered first by "Wrap In".
const WRAPPERS = ['ui::Column', 'ui::Row', 'ui::Flow', 'ui::ColumnLayout', 'ui::RowLayout', 'ui::GridLayout',
                  'ui::StackLayout', 'ui::Item', 'ui::Rectangle', 'ui::Flickable'];

// The sizes of the window offered by "Window Size of the Preview".
const WINDOW_SIZES = [[360, 640, 'Phone'], [768, 1024, 'Tablet'], [800, 600, ''], [1280, 800, 'Laptop'],
                      [1920, 1080, 'Full HD']];

// A literal of a color as the module ui writes it, `ui::color("#1f2937")`.
const COLOR_LITERAL = /^ui::color\("(#[0-9a-fA-F]{6}(?:[0-9a-fA-F]{2})?)"\)$/;

function contains(range, position) {
    const after = (a, b) => a.line > b.line || (a.line === b.line && a.character >= b.character);
    return after(position, range.start) && after(range.end, position);
}

function rangeSize(range) {
    return (range.end.line - range.start.line) * 100000 + (range.end.character - range.start.character);
}

// The text of a number for a property: `56.0` for a real.
function literalOf(number, type) {
    if (type === 'int') {
        return String(Math.round(number));
    }
    return Number.isInteger(number) ? number.toFixed(1) : String(number);
}

class Designer {
    constructor(context, helpers) {
        this.helpers = helpers;
        this.preview = helpers.preview;
        this.uri = null;
        this.model = null;
        this.objects = new Map();
        this.selection = [];
        this.paletteItems = [];
        this.timers = new Map();
        // The selection of the tree changed by the designer itself: not taken as the user's.
        this.updatingTree = false;
        // For the tests: what was applied, what was refused.
        this.applied = [];
        this.refusals = [];

        this.structureEvents = new vscode.EventEmitter();
        this.paletteEvents = new vscode.EventEmitter();
        this.structure = vscode.window.createTreeView('ikizama.designer.structure', {
            treeDataProvider: {
                onDidChangeTreeData: this.structureEvents.event,
                getChildren: (element) => this.structureChildren(element),
                getTreeItem: (element) => this.structureItem(element),
                getParent: (element) => this.objects.get(element)?.parent,
            },
            dragAndDropController: {
                dragMimeTypes: [STRUCTURE_MIME],
                dropMimeTypes: [STRUCTURE_MIME, PALETTE_MIME],
                handleDrag: (source, dataTransfer) => {
                    dataTransfer.set(STRUCTURE_MIME, new vscode.DataTransferItem(source));
                },
                handleDrop: (target, dataTransfer) => this.dropOnStructure(target, dataTransfer),
            },
            canSelectMany: true,
            showCollapseAll: true,
        });
        this.palette = vscode.window.createTreeView('ikizama.designer.palette', {
            treeDataProvider: {
                onDidChangeTreeData: this.paletteEvents.event,
                getChildren: (element) => this.paletteChildren(element),
                getTreeItem: (element) => this.paletteItem(element),
            },
            dragAndDropController: {
                dragMimeTypes: [PALETTE_MIME],
                dropMimeTypes: [],
                handleDrag: (source, dataTransfer) => {
                    const items = source.filter((node) => node.item).map((node) => node.item);
                    if (items.length > 0) {
                        dataTransfer.set(PALETTE_MIME, new vscode.DataTransferItem(items));
                    }
                },
            },
            showCollapseAll: true,
        });
        this.properties = new PropertiesView(this);
        this.status = vscode.window.createStatusBarItem(vscode.StatusBarAlignment.Left, 49);

        context.subscriptions.push(
            this.structure,
            this.palette,
            this.status,
            this.structure.onDidChangeSelection((event) => {
                if (!this.updatingTree) {
                    this.select(event.selection, 'structure');
                }
            }),
            vscode.window.registerWebviewViewProvider('ikizama.designer.properties', this.properties),
            vscode.workspace.onDidChangeTextDocument((event) => {
                if (this.uri && event.document.uri.toString() === this.uri.toString() &&
                    event.contentChanges.length > 0) {
                    this.later('model', 250, () => this.refresh());
                }
            }),
            vscode.window.onDidChangeTextEditorSelection((event) => this.editorSelectionChanged(event)),
            vscode.workspace.onDidCloseTextDocument((document) => {
                if (this.uri && document.uri.toString() === this.uri.toString()) {
                    this.close();
                }
            }));
        this.preview.onNotification((method, params) => this.notified(method, params));
    }

    active() {
        return this.uri !== null;
    }

    client() {
        const client = this.helpers.client();
        if (!client) {
            throw new Error('the language server is not running: the visual editor needs it');
        }
        return client;
    }

    later(key, delay, action) {
        clearTimeout(this.timers.get(key));
        this.timers.set(key, setTimeout(() => {
            this.timers.delete(key);
            action();
        }, delay));
    }

    // --- Opening ---

    async open(uri) {
        const document = uri ? await vscode.workspace.openTextDocument(uri) : vscode.window.activeTextEditor?.document;
        if (!document || document.languageId !== 'ikui' || document.isUntitled) {
            vscode.window.showErrorMessage('Ikizama: the visual editor opens a saved .ikui file.');
            return false;
        }
        if (!this.helpers.client()) {
            vscode.window.showErrorMessage('Ikizama: the visual editor needs the language server `ikizama-lsp`.');
            return false;
        }
        await vscode.window.showTextDocument(document, {viewColumn: vscode.ViewColumn.One, preserveFocus: true});
        this.uri = document.uri;
        this.selection = [];
        vscode.commands.executeCommand('setContext', 'ikizama.designerOpen', true);
        if (!(await this.preview.start(document.uri, {design: true}))) {
            this.close();
            return false;
        }
        await this.refresh();
        await this.refreshPalette();
        this.status.text = `$(layout) ${path.basename(document.uri.fsPath)}`;
        this.status.tooltip = 'The visual editor of this file: Structure, Palette and Properties in the Ikizama Designer ' +
                              'views, the component shown in the window of the preview.';
        this.status.command = 'workbench.view.extension.ikizama-designer';
        this.status.show();
        await vscode.commands.executeCommand('workbench.view.extension.ikizama-designer');
        return true;
    }

    close() {
        this.uri = null;
        this.model = null;
        this.objects.clear();
        this.selection = [];
        this.status.hide();
        vscode.commands.executeCommand('setContext', 'ikizama.designerOpen', false);
        this.structureEvents.fire();
        this.paletteItems = [];
        this.paletteEvents.fire();
        this.properties.show(null);
    }

    // --- The model of the file ---

    async refresh() {
        if (!this.uri) {
            return;
        }
        const client = this.helpers.client();
        if (!client) {
            return;
        }
        try {
            const model = await client.sendRequest(
                'ikui/designer/model', {textDocument: {uri: client.code2ProtocolConverter.asUri(this.uri)}});
            this.model = model;
            this.objects.clear();
            for (const component of model.components) {
                for (const object of component.objects) {
                    this.objects.set(object.path, object);
                }
            }
            // The objects that are no more leave the selection.
            this.selection = this.selection.filter((selected) => this.objects.has(selected));
            this.structureEvents.fire();
            await this.properties.refresh();
        } catch (error) {
            this.helpers.output.appendLine(`ikui/designer/model: ${error.message}`);
        }
    }

    async refreshPalette() {
        const client = this.helpers.client();
        if (!client || !this.uri) {
            return;
        }
        try {
            const palette = await client.sendRequest(
                'ikui/designer/palette', {textDocument: {uri: client.code2ProtocolConverter.asUri(this.uri)}});
            this.paletteItems = palette.items;
            this.paletteEvents.fire();
        } catch (error) {
            this.helpers.output.appendLine(`ikui/designer/palette: ${error.message}`);
        }
    }

    structureChildren(element) {
        if (!this.model) {
            return [];
        }
        if (!element) {
            return this.model.components.map((component) => component.objects[0]?.path).filter(Boolean);
        }
        return this.objects.get(element)?.children ?? [];
    }

    structureItem(element) {
        const object = this.objects.get(element);
        const root = object && !object.parent;
        const item = new vscode.TreeItem(root ? element : object?.class ?? element,
                                         object?.children.length > 0 ? vscode.TreeItemCollapsibleState.Expanded
                                                                     : vscode.TreeItemCollapsibleState.None);
        item.id = element;
        if (!object) {
            return item;
        }
        const shown = object.values.find((value) => value.literal && ['text', 'title'].includes(value.name));
        item.description = [root ? object.class : '', object.id ? `#${object.id}` : '', object.inside ?? '',
                            shown ? shown.value : ''].filter(Boolean).join(' ');
        item.tooltip = new vscode.MarkdownString(`\`${object.path}\`${object.closed ? '' : ' (its `}` is missing)'}`);
        item.iconPath = new vscode.ThemeIcon(root ? 'symbol-class'
                                             : object.inside === 'for' ? 'symbol-array'
                                             : object.inside ? 'symbol-boolean'
                                             : 'symbol-field');
        item.contextValue = root ? 'ikizamaComponent' : 'ikizamaObject';
        return item;
    }

    paletteChildren(element) {
        const categoryOf = (item) => item.category ?? item.library ?? 'This program';
        if (!element) {
            const categories = [...new Set(this.paletteItems.map(categoryOf))];
            categories.sort((a, b) => a.localeCompare(b));
            return categories.map((name) => ({category: name}));
        }
        if (element.category) {
            return this.paletteItems.filter((item) => categoryOf(item) === element.category)
                .sort((a, b) => a.name.localeCompare(b.name))
                .map((item) => ({item}));
        }
        return [];
    }

    paletteItem(element) {
        if (element.category) {
            const item = new vscode.TreeItem(element.category, vscode.TreeItemCollapsibleState.Expanded);
            item.id = `category:${element.category}`;
            return item;
        }
        const entry = element.item;
        const short = entry.name.substring(entry.name.lastIndexOf(':') + 1);
        const item = new vscode.TreeItem(short, vscode.TreeItemCollapsibleState.None);
        item.id = `class:${entry.name}`;
        item.description = entry.name !== short ? entry.name : undefined;
        const documentation = new vscode.MarkdownString(`**${entry.name}**${entry.base ? ` : ${entry.base}` : ''}`);
        if (entry.import) {
            documentation.appendMarkdown(`\n\nAdds \`import ${entry.import};\``);
        }
        if (entry.documentation) {
            documentation.appendMarkdown(`\n\n${entry.documentation}`);
        }
        item.tooltip = documentation;
        item.iconPath = new vscode.ThemeIcon('symbol-class');
        item.contextValue = 'ikizamaPaletteItem';
        return item;
    }

    // --- The selection ---

    // The objects selected, from the preview, the Structure or the editor; told to the others.
    async select(paths, source) {
        paths = paths.filter((selected) => this.objects.has(selected));
        this.selection = paths;
        if (source !== 'structure' && paths.length > 0) {
            this.updatingTree = true;
            try {
                await this.structure.reveal(paths[0], {select: true, focus: false, expand: true});
            } catch (error) {
                // A view that is not shown.
            } finally {
                setTimeout(() => (this.updatingTree = false), 100);
            }
        }
        if (source === 'structure') {
            if (this.preview.running()) {
                this.preview.request('preview/select', {file: this.uri.fsPath, paths}).catch(() => {});
            }
            const object = this.objects.get(paths[0]);
            if (object) {
                await this.preview.reveal({file: this.uri.fsPath, line: object.range.start.line,
                                           character: object.range.start.character, end: object.range.end});
            }
        }
        await this.properties.refresh();
    }

    editorSelectionChanged(event) {
        if (!this.uri || event.textEditor.document.uri.toString() !== this.uri.toString() || this.preview.revealing) {
            return;
        }
        const position = event.selections[0]?.active;
        if (!position) {
            return;
        }
        this.later('cursor', 200, () => {
            let best = null;
            for (const object of this.objects.values()) {
                if (contains(object.range, position) && (!best || rangeSize(object.range) < rangeSize(best.range))) {
                    best = object;
                }
            }
            if (best && (this.selection.length !== 1 || this.selection[0] !== best.path)) {
                this.select([best.path], 'editor');
            }
        });
    }

    // --- The preview ---

    notified(method, params) {
        if (!this.active()) {
            return;
        }
        if (method === 'preview/selected') {
            const objects = params.objects ?? (params.object ? [params.object.path] : []);
            this.select(objects, 'preview');
        }
        else if (method === 'preview/reloaded') {
            if (params.kind === 'rebuilt' || params.kind === 'started') {
                // The objects selected are made again.
                if (this.selection.length > 0 && this.preview.running()) {
                    this.preview.request('preview/select', {file: this.uri.fsPath, paths: this.selection})
                        .catch(() => {});
                }
            }
        }
    }

    // --- The operations ---

    // Applies operations one after the other (each one may be a function of the answer to the one before it), as one
    // change of the editor when it is open (one undo). The object that the last one made or changed is selected.
    async apply(operations, {quiet = false} = {}) {
        if (!this.uri) {
            return null;
        }
        let client;
        try {
            client = this.client();
        } catch (error) {
            vscode.window.showErrorMessage(`Ikizama: ${error.message}`);
            return null;
        }
        const document = await vscode.workspace.openTextDocument(this.uri);
        let answer = null;
        for (let index = 0; index < operations.length; ++index) {
            const operation = typeof operations[index] === 'function' ? operations[index](answer) : operations[index];
            if (!operation) {
                break;
            }
            let result;
            try {
                result = await client.sendRequest('ikui/designer/apply', {
                    textDocument: {uri: client.code2ProtocolConverter.asUri(this.uri)},
                    version: document.version,
                    operation,
                });
            } catch (error) {
                vscode.window.showErrorMessage(`Ikizama: ${error.message}`);
                return null;
            }
            if (result.refused) {
                this.refusals.push(result.refused);
                if (!quiet) {
                    vscode.window.showWarningMessage(`Ikizama: ${result.refused}`);
                }
                // What came before stays: the editor's undo takes it back.
                return null;
            }
            const edit = await client.protocol2CodeConverter.asWorkspaceEdit(result.edit);
            const edits = edit.get(this.uri) ?? [];
            const editor = vscode.window.visibleTextEditors.find(
                (visible) => visible.document.uri.toString() === this.uri.toString());
            let done;
            if (editor) {
                done = await editor.edit((builder) => {
                    for (const change of edits) {
                        builder.replace(change.range, change.newText);
                    }
                }, {undoStopBefore: index === 0, undoStopAfter: index === operations.length - 1});
            }
            else {
                done = await vscode.workspace.applyEdit(edit);
            }
            if (!done) {
                vscode.window.showWarningMessage('Ikizama: the change of the visual editor could not be applied');
                return null;
            }
            this.applied.push(operation);
            answer = result;
        }
        await this.refresh();
        // The preview follows the text at once, not after the pause of the typing.
        this.preview.flush(document);
        if (answer?.object) {
            await this.select([answer.object], 'preview');
            if (this.preview.running()) {
                this.preview.request('preview/select', {file: this.uri.fsPath, paths: [answer.object]})
                    .catch(() => {});
            }
        }
        return answer;
    }

    // The objects of a command: those given, else the selection.
    targets(objects) {
        const list = (objects && objects.length > 0 ? objects : this.selection).filter((path) => this.objects.has(path));
        if (list.length === 0) {
            vscode.window.showInformationMessage('Ikizama: select an object first (in the Structure or in the preview).');
        }
        return list;
    }

    async remove(objects) {
        const list = this.targets(objects).filter((selected) => this.objects.get(selected)?.parent);
        return list.length > 0 ? this.apply([{kind: 'remove', objects: list}]) : null;
    }

    async duplicate(objects) {
        const [first] = this.targets(objects);
        return first ? this.apply([{kind: 'duplicate', object: first}]) : null;
    }

    async wrap(className, objects) {
        const list = this.targets(objects);
        if (list.length === 0) {
            return null;
        }
        if (!className) {
            const others = this.paletteItems.map((item) => item.name).filter((name) => !WRAPPERS.includes(name));
            const picked = await vscode.window.showQuickPick([...WRAPPERS, ...others.sort()],
                                                             {placeHolder: 'Wrap the objects in'});
            if (!picked) {
                return null;
            }
            className = picked;
        }
        const entry = this.paletteItems.find((item) => item.name === className);
        return this.apply([{kind: 'wrap', objects: list, class: className, import: entry?.import}]);
    }

    async unwrap(objects) {
        const [first] = this.targets(objects);
        return first ? this.apply([{kind: 'unwrap', object: first}]) : null;
    }

    async setId(objects, name) {
        const [first] = this.targets(objects);
        if (!first) {
            return null;
        }
        if (name === undefined) {
            name = await vscode.window.showInputBox({
                prompt: `The id of ${first} (empty: one made from its class)`,
                value: this.objects.get(first)?.id ?? '',
            });
            if (name === undefined) {
                return null;
            }
        }
        return this.apply([{kind: 'setId', object: first, name}]);
    }

    // The text of the objects, as the members of an object: for paste, here or in another file.
    textOf(objects) {
        const document = vscode.workspace.textDocuments.find((open) => open.uri.toString() === this.uri.toString());
        if (!document) {
            return '';
        }
        return objects.map((selected) => this.objects.get(selected))
            .filter(Boolean)
            .map((object) => document.getText(new vscode.Range(object.range.start.line, object.range.start.character,
                                                               object.range.end.line, object.range.end.character)))
            .join('\n');
    }

    async copy(objects) {
        const list = this.targets(objects).filter((selected) => this.objects.get(selected)?.parent);
        if (list.length > 0) {
            await vscode.env.clipboard.writeText(this.textOf(list));
        }
        return list.length > 0;
    }

    async cut(objects) {
        return (await this.copy(objects)) ? this.remove(objects) : null;
    }

    // Where a new object goes for the selection: into it, else after it in its parent.
    placesFor(selected) {
        const object = this.objects.get(selected);
        if (!object) {
            const root = this.model?.components[0]?.objects[0];
            return root ? [{parent: root.path}] : [];
        }
        const places = [{parent: object.path}];
        if (object.parent) {
            const siblings = this.objects.get(object.parent)?.children ?? [];
            const next = siblings[siblings.indexOf(object.path) + 1];
            const nextObject = next && this.objects.get(next);
            places.push(nextObject && !nextObject.inside ? {before: next} : {parent: object.parent});
        }
        return places;
    }

    // An operation tried at each place until one is taken (an object that takes no children refuses it).
    async applyAtPlaces(places, make) {
        for (let index = 0; index < places.length; ++index) {
            const refusals = this.refusals.length;
            const answer = await this.apply([make(places[index])], {quiet: index < places.length - 1});
            if (answer || this.refusals.length === refusals) {
                return answer;
            }
        }
        return null;
    }

    async paste(objects) {
        const text = await vscode.env.clipboard.readText();
        if (!text.trim()) {
            return null;
        }
        const [first] = objects && objects.length > 0 ? objects : this.selection;
        return this.applyAtPlaces(this.placesFor(first), (place) => ({kind: 'insert', place, text}));
    }

    // A class of the palette into the selection (or after it).
    async insert(entry, objects) {
        if (!entry) {
            return null;
        }
        const [first] = objects && objects.length > 0 ? objects : this.selection;
        return this.applyAtPlaces(this.placesFor(first),
                                  (place) => ({kind: 'insert', place, class: entry.name, import: entry.import}));
    }

    async undo(which) {
        const document = await vscode.workspace.openTextDocument(this.uri);
        await vscode.window.showTextDocument(document, {viewColumn: vscode.ViewColumn.One, preserveFocus: false});
        await vscode.commands.executeCommand(which);
    }

    async editInText(objects, range) {
        const [first] = objects ?? this.selection;
        const object = this.objects.get(first);
        const target = range ?? object?.range;
        if (!target) {
            return;
        }
        const document = await vscode.workspace.openTextDocument(this.uri);
        const editor = await vscode.window.showTextDocument(document, {viewColumn: vscode.ViewColumn.One});
        const start = new vscode.Position(target.start.line, target.start.character);
        const end = new vscode.Position(target.end.line, target.end.character);
        editor.selection = range ? new vscode.Selection(start, end) : new vscode.Selection(start, start);
        editor.revealRange(new vscode.Range(start, end), vscode.TextEditorRevealType.InCenterIfOutsideViewport);
    }

    // The handler of an object: shown, or made (`onClicked { }`) with the cursor in it.
    async handler(name, objects) {
        const [first] = objects ?? this.selection;
        const object = this.objects.get(first);
        if (!object) {
            return null;
        }
        let written = object.handlers.find((handler) => handler.name === name);
        if (!written) {
            const answer = await this.apply([{kind: 'addHandler', object: first, name}]);
            if (!answer) {
                return null;
            }
            written = this.objects.get(answer.object ?? first)?.handlers.find((handler) => handler.name === name);
            if (!written) {
                return null;
            }
        }
        const document = await vscode.workspace.openTextDocument(this.uri);
        const editor = await vscode.window.showTextDocument(document, {viewColumn: vscode.ViewColumn.One});
        // Inside its braces.
        const end = new vscode.Position(written.range.end.line, written.range.end.character);
        const inside = end.character > 1 ? end.translate(0, -2) : end;
        editor.selection = new vscode.Selection(inside, inside);
        editor.revealRange(new vscode.Range(inside, inside), vscode.TextEditorRevealType.InCenterIfOutsideViewport);
        return written;
    }

    async windowSize(size) {
        if (!this.preview.running()) {
            return null;
        }
        if (!size) {
            const picked = await vscode.window.showQuickPick(
                [...WINDOW_SIZES.map(([width, height, label]) => ({label: `${width} × ${height}`, description: label,
                                                                   size: {width, height}})),
                 {label: 'Other…', size: null}],
                {placeHolder: 'The size of the window of the preview'});
            if (!picked) {
                return null;
            }
            size = picked.size;
            if (!size) {
                const text = await vscode.window.showInputBox({prompt: 'width × height', value: '1024 × 768'});
                const match = /^\s*(\d+)\s*[x×]\s*(\d+)\s*$/.exec(text ?? '');
                if (!match) {
                    return null;
                }
                size = {width: Number(match[1]), height: Number(match[2])};
            }
        }
        return this.preview.request('preview/resize', size);
    }

    async dropOnStructure(target, dataTransfer) {
        if (!target) {
            return;
        }
        const fromPalette = dataTransfer.get(PALETTE_MIME);
        if (fromPalette) {
            const [entry] = fromPalette.value;
            await this.apply([{kind: 'insert', place: {parent: target}, class: entry.name, import: entry.import}]);
            return;
        }
        const moved = dataTransfer.get(STRUCTURE_MIME);
        if (moved) {
            const [object] = moved.value;
            if (object && object !== target && this.objects.get(object)?.parent) {
                await this.apply([{kind: 'move', object, place: {parent: target}}]);
            }
        }
    }

    // What the panel of the properties asks.
    async fromProperties(message) {
        const [object] = this.selection;
        switch (message.type) {
            case 'set':
                return this.apply([{kind: 'setProperty', object: message.object ?? object, name: message.name,
                                    value: message.value}]);
            case 'number':
                return this.apply([{kind: 'setProperty', object: message.object ?? object, name: message.name,
                                    value: literalOf(message.value, message.valueType)}]);
            case 'remove':
                return this.apply([{kind: 'removeProperty', object: message.object ?? object, name: message.name}]);
            case 'setId':
                return this.setId([message.object ?? object], message.name);
            case 'editText':
                return this.editInText([message.object ?? object], message.range);
            case 'handler':
                return this.handler(message.name, [message.object ?? object]);
            case 'browse': {
                const picked = await vscode.window.showOpenDialog(
                    {defaultUri: vscode.Uri.file(path.dirname(this.uri.fsPath)), canSelectMany: false});
                if (!picked || picked.length === 0) {
                    return null;
                }
                const relative = path.relative(path.dirname(this.uri.fsPath), picked[0].fsPath).split(path.sep).join('/');
                return this.apply([{kind: 'setProperty', object: message.object ?? object, name: message.name,
                                    value: JSON.stringify(relative)}]);
            }
            default:
                return null;
        }
    }

    dispose() {
        for (const timer of this.timers.values()) {
            clearTimeout(timer);
        }
    }
}

// The panel of the properties of the object selected: a webview of the side bar.
class PropertiesView {
    constructor(designer) {
        this.designer = designer;
        this.view = null;
        // What it shows now (for the tests).
        this.shown = null;
        this.requested = 0;
    }

    resolveWebviewView(view) {
        this.view = view;
        view.webview.options = {enableScripts: true};
        view.webview.html = this.html(view.webview);
        view.webview.onDidReceiveMessage((message) => {
            if (message.type === 'ready') {
                this.post();
            }
            else {
                this.designer.fromProperties(message);
            }
        });
        view.onDidChangeVisibility(() => view.visible && this.post());
    }

    async refresh() {
        const designer = this.designer;
        const [object] = designer.selection;
        const client = designer.helpers.client();
        if (!object || !client || !designer.uri) {
            this.show(null);
            return;
        }
        const request = ++this.requested;
        try {
            const properties = await client.sendRequest('ikui/designer/properties', {
                textDocument: {uri: client.code2ProtocolConverter.asUri(designer.uri)},
                object,
            });
            if (request === this.requested) {
                this.show(properties);
            }
        } catch (error) {
            if (request === this.requested) {
                this.show(null);
            }
        }
    }

    show(properties) {
        this.shown = properties;
        this.post();
    }

    post() {
        if (this.view) {
            this.view.webview.postMessage({type: 'show', properties: this.shown, colorLiteral: COLOR_LITERAL.source,
                                           count: this.designer.selection.length});
        }
    }

    html(webview) {
        const nonce = Array.from({length: 24}, () => Math.floor(Math.random() * 36).toString(36)).join('');
        return `<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8">
<meta http-equiv="Content-Security-Policy" content="default-src 'none'; style-src ${webview.cspSource} 'unsafe-inline'; script-src 'nonce-${nonce}';">
<meta name="viewport" content="width=device-width, initial-scale=1.0">
<style>
  body { padding: 0 8px 12px; font-family: var(--vscode-font-family); font-size: var(--vscode-font-size); color: var(--vscode-foreground); }
  .empty { opacity: 0.7; padding: 8px 0; }
  .head { display: flex; gap: 6px; align-items: center; margin: 8px 0 4px; }
  .head .class { font-weight: 600; }
  .head .path { opacity: 0.6; font-size: 0.9em; }
  input, select { background: var(--vscode-input-background); color: var(--vscode-input-foreground); border: 1px solid var(--vscode-input-border, transparent); padding: 2px 4px; font: inherit; min-width: 0; }
  input[type=checkbox] { width: auto; }
  input[type=color] { width: 28px; height: 22px; padding: 0 1px; }
  details { margin-top: 6px; }
  summary { cursor: pointer; font-weight: 600; text-transform: uppercase; font-size: 0.85em; opacity: 0.85; padding: 2px 0; }
  .row { display: grid; grid-template-columns: minmax(70px, 38%) 1fr auto; gap: 4px; align-items: center; padding: 1px 0; }
  .row .name { overflow: hidden; text-overflow: ellipsis; white-space: nowrap; }
  .row .name.given { font-weight: 600; }
  .row .editor { display: flex; gap: 3px; min-width: 0; }
  .row .editor > * { flex: 1; }
  .row .editor > input[type=color], .row .editor > input[type=checkbox], .row .editor > button { flex: none; }
  code { font-family: var(--vscode-editor-font-family); font-size: 0.95em; overflow: hidden; text-overflow: ellipsis; white-space: nowrap; display: block; padding: 2px 0; }
  button { background: none; border: none; color: var(--vscode-textLink-foreground); cursor: pointer; padding: 0 3px; font: inherit; }
  button:hover { color: var(--vscode-textLink-activeForeground); }
  .filter { width: 100%; box-sizing: border-box; margin: 4px 0; }
  .handler { display: flex; justify-content: space-between; padding: 1px 0; }
</style>
</head>
<body>
<div id="root"><div class="empty">Select an object in the Structure or in the preview.</div></div>
<script nonce="${nonce}">
const vscode = acquireVsCodeApi();
const root = document.getElementById('root');
let filter = '';
let colorLiteral = null;
const send = (message) => vscode.postMessage(message);
function element(tag, attributes = {}, ...children) {
    const node = document.createElement(tag);
    for (const [key, value] of Object.entries(attributes)) {
        if (key.startsWith('on')) { node.addEventListener(key.substring(2), value); }
        else if (key === 'className') { node.className = value; }
        else if (value !== undefined && value !== null && value !== false) { node.setAttribute(key, value === true ? '' : value); }
    }
    for (const child of children) { if (child !== null && child !== undefined) node.append(child); }
    return node;
}
function stringValue(text) { try { const value = JSON.parse(text); return typeof value === 'string' ? value : null; } catch (e) { return null; } }
function editorOf(property, object) {
    const value = property.value;
    const text = value ? (value.text ?? '') : '';
    const type = property.type ?? '';
    const color = colorLiteral && (property.editor === 'color' || type.includes('Color')) ? new RegExp(colorLiteral).exec(text) : null;
    const expression = value && !value.literal && !color && !(property.choices && property.choices.includes(text));
    if (expression) {
        return [element('code', {title: text}, text), element('button', {title: 'Edit in the text', onclick: () => send({type: 'editText', object, range: value.range})}, '✎')];
    }
    const set = (written) => send({type: 'set', object, name: property.name, value: written});
    const parts = [];
    if (property.choices) {
        const select = element('select', {onchange: (event) => event.target.value && set(event.target.value)},
            element('option', {value: ''}, value ? '' : (property.default ?? '—')),
            ...property.choices.map((choice) => element('option', {value: choice, selected: choice === text}, choice.substring(choice.lastIndexOf(':') + 1))));
        parts.push(select);
    }
    else if (type === 'bool') {
        parts.push(element('input', {type: 'checkbox', checked: text === 'true', onchange: (event) => set(event.target.checked ? 'true' : 'false')}));
    }
    else if (type === 'int' || type === 'real') {
        parts.push(element('input', {type: 'number', value: text, placeholder: property.default ?? '', min: property.minimum, max: property.maximum,
            step: property.step ?? (type === 'int' ? 1 : 'any'),
            onchange: (event) => event.target.value !== '' && send({type: 'number', object, name: property.name, value: Number(event.target.value), valueType: type})}));
    }
    else if (type === 'string') {
        const shown = value ? stringValue(text) ?? text : '';
        parts.push(element('input', {type: 'text', value: shown, placeholder: property.default ?? '', onchange: (event) => set(JSON.stringify(event.target.value))}));
        if (property.editor === 'file') {
            parts.push(element('button', {title: 'Choose a file', onclick: () => send({type: 'browse', object, name: property.name})}, '…'));
        }
    }
    else if (property.editor === 'color' || type.includes('Color')) {
        parts.push(element('input', {type: 'color', value: color ? color[1].substring(0, 7) : '#000000', onchange: (event) => set('ui::color("' + event.target.value + '")')}));
        parts.push(element('input', {type: 'text', value: text, placeholder: property.default ?? '', onchange: (event) => event.target.value && set(event.target.value)}));
    }
    else {
        parts.push(element('input', {type: 'text', value: text, placeholder: property.default ?? type, onchange: (event) => event.target.value && set(event.target.value)}));
    }
    if (property.suggestions && property.suggestions.length > 0) {
        parts.push(element('select', {title: 'A value of the theme', className: 'theme', onchange: (event) => event.target.value && set(event.target.value)},
            element('option', {value: ''}, 'Theme…'),
            ...property.suggestions.map((suggestion) => element('option', {value: suggestion, selected: suggestion === text}, suggestion.substring(suggestion.lastIndexOf('.') + 1)))));
    }
    return parts;
}
function show(properties, count) {
    root.replaceChildren();
    if (!properties) {
        root.append(element('div', {className: 'empty'}, 'Select an object in the Structure or in the preview.'));
        return;
    }
    const object = properties.object;
    root.append(element('div', {className: 'head'}, element('span', {className: 'class'}, properties.class),
        element('span', {className: 'path'}, object + (count > 1 ? ' (+' + (count - 1) + ')' : ''))));
    if (object.includes('/')) {
        root.append(element('div', {className: 'row'}, element('span', {className: 'name'}, 'id'),
            element('div', {className: 'editor'}, element('input', {type: 'text', value: properties.id ?? '', placeholder: 'none', onchange: (event) => send({type: 'setId', object, name: event.target.value})})), element('span')));
    }
    root.append(element('input', {className: 'filter', type: 'search', placeholder: 'Filter the properties', value: filter,
        oninput: (event) => { filter = event.target.value.toLowerCase(); show(properties, count); document.querySelector('.filter').focus(); }}));
    const groups = new Map();
    for (const property of properties.properties) {
        if (filter && !property.name.toLowerCase().includes(filter)) continue;
        const group = property.group ?? (property.name.includes('.') ? property.name.substring(0, property.name.indexOf('.')) : 'Properties');
        if (!groups.has(group)) groups.set(group, []);
        groups.get(group).push(property);
    }
    for (const [group, list] of groups) {
        const given = list.some((property) => property.value);
        const details = element('details', {open: given || groups.size <= 3 || filter !== ''}, element('summary', {}, group));
        for (const property of list) {
            const name = element('span', {className: property.value ? 'name given' : 'name', title: (property.type ?? '') + (property.documentation ? '\\n\\n' + property.documentation : '')}, property.name);
            const remove = property.value ? element('button', {title: 'Remove the value', onclick: () => send({type: 'remove', object, name: property.name})}, '×') : element('span');
            details.append(element('div', {className: 'row', 'data-name': property.name}, name, element('div', {className: 'editor'}, ...editorOf(property, object)), remove));
        }
        root.append(details);
    }
    if (properties.handlers.length > 0) {
        const details = element('details', {open: true}, element('summary', {}, 'Handlers'));
        for (const handler of properties.handlers) {
            details.append(element('div', {className: 'handler'}, element('span', {title: handler.documentation ?? ''}, handler.name),
                element('button', {onclick: () => send({type: 'handler', object, name: handler.name})}, handler.range ? 'Go to' : 'Add')));
        }
        root.append(details);
    }
}
window.addEventListener('message', (event) => {
    if (event.data.type === 'show') { colorLiteral = event.data.colorLiteral; show(event.data.properties, event.data.count); }
});
send({type: 'ready'});
</script>
</body>
</html>`;
    }
}

function setUpDesigner(context, helpers) {
    const designer = new Designer(context, helpers);
    const register = (name, action) => context.subscriptions.push(vscode.commands.registerCommand(name, action));
    // The commands of the views get the element clicked and the elements selected.
    const objectsOf = (element, selected) => (selected && selected.length > 0 ? selected : element ? [element] : undefined);
    register('ikizama.openDesigner', (uri) => designer.open(uri));
    register('ikizama.designer.close', async () => {
        designer.close();
        await designer.preview.stop();
    });
    register('ikizama.designer.refresh', async () => {
        await designer.refresh();
        await designer.refreshPalette();
    });
    register('ikizama.designer.delete', (element, selected) => designer.remove(objectsOf(element, selected)));
    register('ikizama.designer.duplicate', (element, selected) => designer.duplicate(objectsOf(element, selected)));
    register('ikizama.designer.wrap', (element, selected) => designer.wrap(
        typeof element === 'string' && !designer.objects.has(element) ? element : undefined,
        typeof element === 'string' && !designer.objects.has(element) ? selected : objectsOf(element, selected)));
    register('ikizama.designer.unwrap', (element, selected) => designer.unwrap(objectsOf(element, selected)));
    register('ikizama.designer.setId', (element, selected, name) => designer.setId(objectsOf(element, selected), name));
    register('ikizama.designer.copy', (element, selected) => designer.copy(objectsOf(element, selected)));
    register('ikizama.designer.cut', (element, selected) => designer.cut(objectsOf(element, selected)));
    register('ikizama.designer.paste', (element, selected) => designer.paste(objectsOf(element, selected)));
    register('ikizama.designer.editInText', (element, selected) => designer.editInText(objectsOf(element, selected)));
    register('ikizama.designer.undo', () => designer.undo('undo'));
    register('ikizama.designer.redo', () => designer.undo('redo'));
    register('ikizama.designer.insert', (entry) => designer.insert(entry?.item ?? entry));
    register('ikizama.designer.windowSize', (size) => designer.windowSize(size));
    register('ikizama.designer.appearance', (words) => vscode.commands.executeCommand('ikizama.previewAppearance', words));
    context.subscriptions.push({dispose: () => designer.dispose()});
    return designer;
}

module.exports = {setUpDesigner};
