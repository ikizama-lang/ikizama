// T94: the panel of the profiles, **Ikizama Profile**: the memory of a program and the garbage collector in the time, who
// spends the time and who allocates; U37: of an application of the GUI also its frames, with what made the slow ones slow. It follows a program that runs: one started by **Profile File** (the lines of
// `--profile-live`) or by the debugger (the events `ikizama/memory`). The page is media/profile.js.
'use strict';

const vscode = require('vscode');
const fs = require('fs');
const path = require('path');

// How often the file of the running program is read.
const READ_EVERY = 250;

class ProfilePanel {
    constructor(context) {
        this.context = context;
        this.panel = null;
        this.ready = false;
        // What a page opened later needs to show the same: the messages of the program shown.
        this.messages = [];
        // For the tests: the last thing drawn.
        this.drawn = null;
        this.callsFile = null;
    }

    page(webview) {
        const uri = (name) => webview.asWebviewUri(vscode.Uri.joinPath(this.context.extensionUri, 'media', name));
        return `<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta http-equiv="Content-Security-Policy" content="default-src 'none'; style-src ${webview.cspSource} 'unsafe-inline'; script-src ${webview.cspSource};">
<link rel="stylesheet" href="${uri('profile.css')}">
<title>Ikizama Profile</title>
</head>
<body>
${BODY}
<script src="${uri('profile.js')}"></script>
</body>
</html>`;
    }

    show(column = vscode.ViewColumn.Beside) {
        if (this.panel) {
            this.panel.reveal(undefined, true);
            return;
        }
        this.ready = false;
        this.panel = vscode.window.createWebviewPanel(
            'ikizama.profile', 'Ikizama Profile', {viewColumn: column, preserveFocus: true},
            {enableScripts: true, retainContextWhenHidden: true,
             localResourceRoots: [vscode.Uri.joinPath(this.context.extensionUri, 'media')]});
        this.panel.onDidDispose(() => {
            this.panel = null;
            this.ready = false;
        });
        this.panel.webview.onDidReceiveMessage((message) => this.received(message));
        this.panel.webview.html = this.page(this.panel.webview);
    }

    // Where the panel is.
    column() {
        return this.panel?.viewColumn;
    }

    async received(message) {
        switch (message.kind) {
            case 'ready':
                this.ready = true;
                this.messages.forEach((sent) => this.panel?.webview.postMessage(sent));
                break;
            case 'drawn':
                this.drawn = message;
                break;
            case 'calls':
                if (this.callsFile) {
                    await vscode.commands.executeCommand('vscode.open', vscode.Uri.file(this.callsFile));
                }
                break;
            case 'open': {
                const at = new vscode.Position(message.line - 1, 0);
                try {
                    await vscode.window.showTextDocument(vscode.Uri.file(message.path), {
                        viewColumn: vscode.ViewColumn.One, selection: new vscode.Range(at, at)});
                } catch (error) {
                    vscode.window.showErrorMessage(`Ikizama: cannot open ${message.path}.`);
                }
                break;
            }
        }
    }

    send(message) {
        this.messages.push(message);
        if (this.ready) {
            this.panel?.webview.postMessage(message);
        }
    }

    // A program begins; what was shown goes.
    start(title, state = 'running') {
        this.messages = [];
        this.drawn = null;
        this.callsFile = null;
        this.send({kind: 'start', title, state});
    }

    // Lines of progressLine() of the profiler (vm/profile.h).
    live(lines) {
        if (lines.length > 0) {
            this.send({kind: 'live', lines});
        }
    }

    // What the program does now: running, paused.
    state(state) {
        this.send({kind: 'state', state});
    }

    // The objects in use in a paused program.
    objects(types) {
        this.send({kind: 'objects', types});
    }

    // The end: the members `ikizama` of the files (null for the ones that there are not).
    end(cpu, heap, callsFile = null) {
        // The whole replaces what came while it ran.
        this.messages = this.messages.filter(({kind}) => ['start', 'objects'].includes(kind) || (kind === 'live' && !heap));
        this.callsFile = callsFile;
        this.send({kind: 'end', cpu, heap, state: 'ended', calls: callsFile !== null});
    }

    // Follows the file that a running program appends its lines to, until stop() is called.
    follow(file) {
        let position = 0;
        let rest = '';
        const read = () => {
            let handle = null;
            try {
                handle = fs.openSync(file, 'r');
                const size = fs.fstatSync(handle).size;
                const buffer = Buffer.alloc(size - position);
                position += fs.readSync(handle, buffer, 0, buffer.length, position);
                // The names of the files may be cut in the middle of a character: whole lines only are decoded.
                const text = Buffer.concat([rest || Buffer.alloc(0), buffer]);
                const end = text.lastIndexOf(10) + 1;
                rest = text.subarray(end);
                this.live(text.subarray(0, end).toString('utf8').split('\n').filter(Boolean).map((line) => JSON.parse(line)));
            } catch (error) {
                // Not there yet.
                if (error.code !== 'ENOENT') {
                    clearInterval(timer);
                }
            } finally {
                if (handle !== null) {
                    fs.closeSync(handle);
                }
            }
        };
        const timer = setInterval(read, READ_EVERY);
        return {
            stop: () => {
                clearInterval(timer);
                read();
                fs.rmSync(file, {force: true});
            },
        };
    }
}

// Also written by the tests of the page.
const BODY = `<header>
    <h1 id="title"></h1>
    <span id="state" role="status"></span>
    <div class="actions"><button id="calls" hidden>Tree of the Calls</button></div>
</header>
<p id="waiting" class="empty">Waiting for the program to begin its work...</p>
<div id="tiles" class="tiles"></div>
<section id="charts" class="chart" hidden>
    <div id="frames-part" hidden>
        <h2>Frames</h2>
        <div id="frames-chart" tabindex="0"></div>
    </div>
    <div id="memory-part">
        <h2>Memory in use</h2>
        <div id="memory-chart" tabindex="0"></div>
        <h2 id="collector-title">Garbage collector</h2>
        <div id="collector-chart" tabindex="0"></div>
    </div>
    <div id="tooltip" class="tooltip" hidden></div>
</section>
<div id="scope" class="scope" hidden><span id="scope-text"></span><button id="scope-all" hidden>Show the Whole Program</button></div>
<div id="tabs" role="tablist"></div>
<div id="table"></div>`;

// T94: the debugged programs: their memory is recorded from the start (`ikizama.debug.memory`), so the panel has all of it
// whenever it is opened.
function setUpDebugMemory(context, panel) {
    let current = null;

    async function askObjects(session) {
        try {
            const {types} = await session.customRequest('memory');
            if (session === current) {
                panel.objects(types);
            }
        } catch (error) {
            // It goes on already.
        }
    }

    context.subscriptions.push(
        vscode.debug.registerDebugAdapterTrackerFactory('ikizama', {
            createDebugAdapterTracker: (session) => (session.configuration.memory !== true ? undefined : {
                onDidSendMessage: (message) => {
                    if (message.type !== 'event') {
                        return;
                    }
                    if (message.event === 'initialized') {
                        current = session;
                        panel.start(path.basename(session.configuration.program ?? session.configuration.target ?? session.name));
                    } else if (session !== current) {
                        return;
                    } else if (message.event === 'ikizama/memory') {
                        if (message.body.profile) {
                            panel.end(null, message.body.profile);
                        } else {
                            panel.live([message.body]);
                        }
                    } else if (message.event === 'stopped') {
                        panel.state('paused');
                        // The objects are counted only for who looks at them.
                        if (panel.panel) {
                            askObjects(session);
                        }
                    } else if (message.event === 'continued') {
                        panel.state('running');
                    }
                },
                onWillReceiveMessage: (message) => {
                    if (session === current && ['continue', 'next', 'stepIn', 'stepOut'].includes(message.command)) {
                        panel.state('running');
                    }
                },
            }),
        }),
        vscode.commands.registerCommand('ikizama.showMemory', async () => {
            panel.show();
            if (current && current === vscode.debug.activeDebugSession) {
                await askObjects(current);
            }
        }));
}

module.exports = {ProfilePanel, setUpDebugMemory, BODY};
