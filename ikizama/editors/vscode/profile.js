// T93: the profiles of the time (docs/tools.md, "The profile of the time"). A program is run with `--profile`; the
// `.cpuprofile` it writes is opened by the viewer of VS Code (the table of the calls, the flame graph) and its times
// are shown at the end of the lines of the source. They come from the member `ikizama` of the file, the summary by
// function and line that ikizama-dev writes next to the calls. T94: the memory is recorded too, in a `.heapprofile` next to it;
// both are in the panel of profilepanel.js, which follows the program while it runs.
'use strict';

const vscode = require('vscode');
const fs = require('fs');
const path = require('path');

const VERSION = 1;
// The profiles kept in the storage of the extension.
const KEPT = 20;
// A line with a smaller part of the time has no text.
const SMALLEST = 0.005;
// The lines with a larger part are marked in the overview ruler.
const HOT = 0.1;

function milliseconds(microseconds) {
    if (microseconds >= 1e6) {
        return `${(microseconds / 1e6).toFixed(2)} s`;
    }
    return `${(microseconds / 1e3).toFixed(microseconds >= 1e5 ? 0 : 1)} ms`;
}

function percent(part) {
    return `${(part * 100).toFixed(part >= 0.1 ? 0 : 1)}%`;
}

// T94: the files of a profile: the one of the time (`.cpuprofile`), of the memory, and the lines written while it runs.
function profileFiles(file) {
    const name = file.slice(0, file.length - path.extname(file).length);
    return {time: `${name}.cpuprofile`, memory: `${name}.heapprofile`, live: `${name}.live`};
}

// The times of a profile by file: its path → [{line (from 0), self, total, wait}]. null: not a profile of Ikizama.
function readTimes(text) {
    const summary = JSON.parse(text).ikizama;
    if (summary?.version !== VERSION) {
        return null;
    }
    const files = new Map();
    const at = (file, line) => {
        const source = summary.files[file]?.path;
        if (!source || !(line > 0)) {
            return null;
        }
        // As the documents of VS Code are named: with the drive in lower case on Windows.
        const name = vscode.Uri.file(path.normalize(source)).fsPath;
        if (!files.has(name)) {
            files.set(name, new Map());
        }
        const lines = files.get(name);
        if (!lines.has(line - 1)) {
            lines.set(line - 1, {line: line - 1, self: 0, total: 0, wait: 0});
        }
        return lines.get(line - 1);
    };
    for (const {file, line, self, total} of summary.lines) {
        const entry = at(file, line);
        if (entry) {
            entry.self += self;
            entry.total += total;
        }
    }
    for (const {file, line, time} of summary.waits) {
        const entry = at(file, line);
        if (entry) {
            entry.wait += time;
        }
    }
    return {time: summary.time, files: new Map([...files].map(([name, lines]) => [name, [...lines.values()]]))};
}

// The place of a line after a change of the text; null: the line was changed away.
function movedLine(line, change) {
    const {start, end} = change.range;
    const added = change.text.split('\n').length - 1;
    const delta = added - (end.line - start.line);
    if (line > end.line || (line === end.line && end.character === 0 && start.character === 0)) {
        return line + delta;
    }
    return line > start.line ? null : line;
}

function setUpProfiles(context, tools) {
    // What the editors show: {time, files} of readTimes(), null for nothing.
    let shown = null;
    const text = vscode.window.createTextEditorDecorationType({
        rangeBehavior: vscode.DecorationRangeBehavior.ClosedClosed,
        after: {margin: '0 0 0 3em', color: new vscode.ThemeColor('editorCodeLens.foreground')},
    });
    const hot = vscode.window.createTextEditorDecorationType({
        overviewRulerColor: new vscode.ThemeColor('charts.orange'),
        overviewRulerLane: vscode.OverviewRulerLane.Right,
        after: {margin: '0 0 0 3em', color: new vscode.ThemeColor('charts.orange')},
    });

    function decorationOf(document, entry) {
        const self = entry.self / shown.time;
        const total = entry.total / shown.time;
        const parts = [];
        if (shown.time > 0 && total >= SMALLEST) {
            parts.push(`${milliseconds(entry.total)} (${percent(total)})`);
        }
        if (entry.wait > 0) {
            parts.push(`waits ${milliseconds(entry.wait)}`);
        }
        if (parts.length === 0 || entry.line >= document.lineCount) {
            return null;
        }
        const details = [`This line: **${milliseconds(entry.self)}**, with what it calls: **${milliseconds(entry.total)}** ` +
                         `of the ${milliseconds(shown.time)} of the profile.`];
        if (entry.wait > 0) {
            details.push(`It waited for ${milliseconds(entry.wait)}, which is not in these times.`);
        }
        const end = document.lineAt(entry.line).range.end;
        return {
            isHot: shown.time > 0 && self >= HOT,
            options: {
                range: new vscode.Range(end, end),
                hoverMessage: new vscode.MarkdownString(details.join('\n\n')),
                renderOptions: {after: {contentText: parts.join(', ')}},
            },
        };
    }

    // The decorations of a document, also for the tests.
    function decorationsOf(document) {
        const lines = document.uri.scheme === 'file' ? shown?.files.get(path.normalize(document.uri.fsPath)) : null;
        return (lines ?? []).map((entry) => decorationOf(document, entry)).filter((decoration) => decoration);
    }

    function decorate() {
        for (const editor of vscode.window.visibleTextEditors) {
            const decorations = decorationsOf(editor.document);
            for (const [type, isHot] of [[text, false], [hot, true]]) {
                editor.setDecorations(type, decorations.filter((decoration) => decoration.isHot === isHot)
                                                       .map((decoration) => decoration.options));
            }
        }
    }

    function show(times) {
        shown = times;
        vscode.commands.executeCommand('setContext', 'ikizama.profileShown', shown !== null);
        decorate();
    }

    // The times follow the text while it is edited; a line changed away loses its own.
    function onChanged({document, contentChanges}) {
        const name = path.normalize(document.uri.fsPath);
        const lines = document.uri.scheme === 'file' ? shown?.files.get(name) : null;
        if (!lines || contentChanges.length === 0) {
            return;
        }
        // The changes are in the coordinates of the text before all of them: the last one first.
        const changes = [...contentChanges].sort((a, b) => b.rangeOffset - a.rangeOffset);
        shown.files.set(name, lines.flatMap((entry) => {
            const line = changes.reduce((current, change) => (current === null ? null : movedLine(current, change)),
                                        entry.line);
            return line === null ? [] : [{...entry, line}];
        }));
        decorate();
    }

    function readProfile(file) {
        let times = null;
        try {
            times = readTimes(fs.readFileSync(file, 'utf8'));
        } catch (error) {
            vscode.window.showErrorMessage(`Ikizama: cannot read the profile ${file}: ${error.message}`);
            return null;
        }
        if (!times) {
            vscode.window.showErrorMessage(`Ikizama: ${path.basename(file)} is not a profile written by this version of Ikizama.`);
        }
        return times;
    }

    // A new file for the profile of a program; the oldest ones go.
    function newFile(name) {
        const folder = path.join((context.storageUri ?? context.globalStorageUri).fsPath, 'profiles');
        fs.mkdirSync(folder, {recursive: true});
        for (const extension of ['.cpuprofile', '.heapprofile', '.live']) {
            const old = fs.readdirSync(folder).filter((file) => file.endsWith(extension))
                .map((file) => path.join(folder, file))
                .map((file) => ({file, time: fs.statSync(file).mtimeMs}))
                .sort((a, b) => b.time - a.time);
            for (const {file} of old.slice(KEPT - 1)) {
                fs.rmSync(file, {force: true});
            }
        }
        const now = new Date();
        const two = (number) => String(number).padStart(2, '0');
        const time = `${now.getFullYear()}-${two(now.getMonth() + 1)}-${two(now.getDate())} ` +
                     `${two(now.getHours())}.${two(now.getMinutes())}.${two(now.getSeconds())}`;
        return path.join(folder, `${name} ${time}.cpuprofile`);
    }

    // Runs the task of a program that writes its profile in a file, then shows it, whatever the program ended with.
    // T94: the panel follows it from the start.
    async function run(task, file) {
        const {panel} = tools;
        show(null);
        panel.start(path.basename(file).replace(/ \S+ \S+$/, ''));
        panel.show();
        const following = panel.follow(profileFiles(file).live);
        try {
            await tools.runToEnd(task);
        } finally {
            following.stop();
        }
        if (!fs.existsSync(file)) {
            // It did not compile, or it was stopped from outside: the terminal says why.
            panel.state('stopped');
            vscode.window.showWarningMessage('Ikizama: the program wrote no profile (see its terminal).');
            return null;
        }
        const times = readProfile(file);
        if (times) {
            show(times);
        }
        // The tree of the calls is in the viewer of VS Code, behind the panel.
        await vscode.commands.executeCommand('vscode.open', vscode.Uri.file(file),
                                             {viewColumn: panel.column() ?? vscode.ViewColumn.Beside, preserveFocus: true});
        panel.end(summaryOf(file), summaryOf(profileFiles(file).memory), file);
        panel.show();
        return file;
    }

    // The member of Ikizama of a file; null when there is none.
    function summaryOf(file) {
        try {
            const summary = JSON.parse(fs.readFileSync(file, 'utf8')).ikizama;
            return summary?.version === VERSION ? summary : null;
        } catch (error) {
            return null;
        }
    }

    // T94: the panel of a profile already written, with the file next to it of the other kind.
    function openPanel(uri) {
        const file = uri ?? vscode.window.tabGroups.activeTabGroup.activeTab?.input?.uri;
        if (!file || !['.cpuprofile', '.heapprofile'].includes(path.extname(file.fsPath))) {
            vscode.window.showErrorMessage('Ikizama: open a .cpuprofile or a .heapprofile file first.');
            return;
        }
        const {time, memory} = profileFiles(file.fsPath);
        const [cpu, heap] = [summaryOf(time), summaryOf(memory)];
        if (!cpu && !heap) {
            vscode.window.showErrorMessage(`Ikizama: ${path.basename(file.fsPath)} is not a profile written by this version of Ikizama.`);
            return;
        }
        tools.panel.start(path.basename(file.fsPath));
        tools.panel.end(cpu, heap, cpu ? time : null);
        tools.panel.show();
    }

    // The times of a profile already written: the one given (from the explorer), else the one of the editor.
    function showTimes(uri) {
        const file = uri ?? vscode.window.tabGroups.activeTabGroup.activeTab?.input?.uri;
        if (!file || path.extname(file.fsPath) !== '.cpuprofile') {
            vscode.window.showErrorMessage('Ikizama: open a .cpuprofile file first.');
            return;
        }
        const times = readProfile(file.fsPath);
        if (times) {
            show(times);
        }
    }

    context.subscriptions.push(
        text,
        hot,
        vscode.window.onDidChangeVisibleTextEditors(decorate),
        vscode.workspace.onDidChangeTextDocument(onChanged),
        vscode.commands.registerCommand('ikizama.showProfileTimes', showTimes),
        vscode.commands.registerCommand('ikizama.openProfile', openPanel),
        vscode.commands.registerCommand('ikizama.hideProfileTimes', () => show(null)));
    return {newFile, run, decorationsOf, shown: () => shown};
}

module.exports = {setUpProfiles, profileFiles, readTimes, movedLine};
