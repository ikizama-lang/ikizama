// Ikizama extension for VS Code: the language server (T54a) with the formatter (T52), the debugger (T53, the adapter
// ikizama-dap; T53b: the changes of the saved files applied to the paused program), the run and compile commands (T49)
// and the Test panel (T54: the `#[test]` functions found by the language server, run by `ikizama-dev test`).
// U11: the applications of the GUI (the files that import `ui`; U19: the components, `.ikui`) run and are debugged by
// `ikizama-gui`, whose declarations of the module ui the language server reads; U32: the preview of the components
// (preview.js), `ikizama-gui --preview --stdio`. T77c: the projects (projects.js), `ikizama-build`. Highlighting, snippets and the editing
// rules are declared in package.json. Plain JavaScript, no build step: the only dependency is the LSP client (`npm ci`).
//
// The tools: the settings, else the ones bundled with a platform package of the extension (T54: one `ikizama-dev` in
// bin/, which is also the language server, the debug adapter and the compiler: `ikizama-dev lsp|dap|compile`), else the
// PATH.
'use strict';

const vscode = require('vscode');
const childProcess = require('child_process');
const fs = require('fs');
const path = require('path');
const {LanguageClient, State} = require('vscode-languageclient/node');
const {setUpPreview} = require('./preview');
const {setUpDesigner} = require('./designer');
const {setUpProfiles, profileFiles} = require('./profile');
const {ProfilePanel, setUpDebugMemory} = require('./profilepanel');
const {setUpProjects} = require('./projects');
const {setUpMcp} = require('./mcp');

let client = null;
let output = null;
// The directory of the extension (for the bundled tools).
let extensionDirectory = __dirname;
let warnedMissingServer = false;
// The context of the extension (its storage), set by activate().
let extensionContext = null;
// U11: the declarations of the module ui written by ikizama-gui, or null.
let guiNatives = null;
// U20: the directory of its libraries (the controls), written the same way; null: none.
let guiLibraries = null;
// T77c: the projects of the workspace (projects.js), set by activate().
let projects = null;
// T93: the profiles (profile.js).
let profiles = null;
// Why the server is not running (for the tests and the log).
let serverProblem = 'not started';

// U19: the languages of the extension: the programs (`.iki`) and the components (`.ikui`).
const LANGUAGES = ['ikizama', 'ikui'];
const SOURCE_FILES = '**/*.{iki,ikui}';

function isSource(document) {
    return Boolean(document) && LANGUAGES.includes(document.languageId);
}

function settings() {
    return vscode.workspace.getConfiguration('ikizama');
}

function executableName(name) {
    return process.platform === 'win32' ? name + '.exe' : name;
}

function toolPath(name) {
    const directory = settings().get('toolsPath', '');
    return directory ? path.join(directory, executableName(name)) : executableName(name);
}

// The commands of ikizama-dev that are the other tools (T54).
const SUBCOMMANDS = {'ikizama-lsp': 'lsp', 'ikizama-dap': 'dap', 'ikizamac': 'compile',
                     'ikizama-build': 'project', 'ikizama-mcp': 'mcp'};

// The ikizama-dev of a platform package of the extension, or null.
function bundledTool() {
    const file = path.join(extensionDirectory, 'bin', executableName('ikizama-dev'));
    return fs.existsSync(file) ? file : null;
}

// A tool to start: {command, args} (args: the command of ikizama-dev that is the tool), or null when it is missing.
// configured: the setting of the tool's own path (`ikizama.languageServer.path`, ...). The order: that setting,
// `ikizama.toolsPath`, the bundled ikizama-dev, the PATH.
function resolveTool(name, configured = '') {
    if (configured || settings().get('toolsPath', '')) {
        const command = findExecutable(configured || toolPath(name));
        if (command || configured || !SUBCOMMANDS[name]) {
            return command ? {command, args: []} : null;
        }
        // T77c: a directory with ikizama-dev alone has the other tools too.
        const dev = findExecutable(toolPath('ikizama-dev'));
        return dev ? {command: dev, args: [SUBCOMMANDS[name]]} : null;
    }
    const bundled = bundledTool();
    if (bundled) {
        return {command: bundled, args: SUBCOMMANDS[name] ? [SUBCOMMANDS[name]] : []};
    }
    const command = findExecutable(executableName(name));
    return command ? {command, args: []} : null;
}

// The tool as the messages name it.
function toolDescription(name, configured = '') {
    return configured || toolPath(name);
}

// The file of an executable: as given when it has a directory, else looked up in the PATH. null when it is missing.
function findExecutable(file) {
    if (path.dirname(file) !== '.') {
        return fs.existsSync(file) ? file : null;
    }
    for (const directory of (process.env.PATH || '').split(path.delimiter)) {
        const candidate = path.join(directory, file);
        if (directory && fs.existsSync(candidate)) {
            return candidate;
        }
    }
    return null;
}

// The warning options of `ikizama.compilerArguments` (`-W x`, `-A x`): the language server understands only these.
function warningArguments() {
    const args = settings().get('compilerArguments', []);
    const result = [];
    for (let i = 0; i + 1 < args.length; ++i) {
        if (args[i] === '-W' || args[i] === '-A') {
            result.push(args[i], args[i + 1]);
            ++i;
        }
    }
    return result;
}

// file: T77c: the program, which sees the libraries of its project as they were built.
function libraryPathArguments(file = null) {
    return [...(file ? projects?.libraryPathArguments(file) ?? [] : []),
            ...settings().get('libraryPaths', []).flatMap((directory) => ['--lib-path', directory])];
}

function libraryArguments(file = null) {
    return [
        ...libraryPathArguments(file),
        // T80: the declarations of the native modules of an application.
        ...settings().get('natives', []).flatMap((file) => ['--natives', file]),
        // U11: and of the module ui.
        ...(guiNatives ? ['--natives', guiNatives] : []),
        // U20: the controls of ikizama-gui.
        ...(guiLibraries ? ['--lib-path', guiLibraries] : []),
    ];
}

// --- The GUI (U11) ---

// The runner of the applications of the GUI, or null: `ikizama.gui.path`, else `ikizama-gui` in `ikizama.toolsPath`,
// else next to the bundled tools, else the PATH.
function resolveGui() {
    const configured = settings().get('gui.path', '');
    if (configured) {
        return findExecutable(configured);
    }
    if (settings().get('toolsPath', '')) {
        return findExecutable(toolPath('ikizama-gui'));
    }
    const bundled = path.join(extensionDirectory, 'bin', executableName('ikizama-gui'));
    if (fs.existsSync(bundled)) {
        return bundled;
    }
    return findExecutable(executableName('ikizama-gui'));
}

// Whether a program is an application of the GUI: it imports the module ui, or it is a file of components (U19).
function importsUi(text) {
    return /^[ \t]*import[ \t]+ui[ \t]*;/m.test(text);
}

function fileImportsUi(file) {
    try {
        return path.extname(file) === '.ikui' || importsUi(fs.readFileSync(file, 'utf8'));
    } catch (error) {
        return false;
    }
}

// Writes the declarations of the module ui with `ikizama-gui --write-natives` into the storage of the extension, for
// the language server, the compiler and the debugger; null without ikizama-gui.
function writeGuiNatives() {
    const gui = resolveGui();
    if (!gui || !extensionContext?.globalStorageUri) {
        return null;
    }
    const file = path.join(extensionContext.globalStorageUri.fsPath, 'ui.json');
    try {
        fs.mkdirSync(path.dirname(file), {recursive: true});
        childProcess.execFileSync(gui, ['--write-natives', file], {timeout: 20000, stdio: 'ignore'});
        return file;
    } catch (error) {
        output?.appendLine(`cannot write the declarations of the module ui with ${gui}: ${error.message}`);
        return null;
    }
}

// U20: the same for the compiled libraries inside ikizama-gui (`import controls;`): their directory, or null.
function writeGuiLibraries() {
    const gui = resolveGui();
    if (!gui || !extensionContext?.globalStorageUri) {
        return null;
    }
    const directory = path.join(extensionContext.globalStorageUri.fsPath, 'libraries');
    try {
        childProcess.execFileSync(gui, ['--write-libraries', directory], {timeout: 20000, stdio: 'ignore'});
        return directory;
    } catch (error) {
        output?.appendLine(`cannot write the libraries of ${gui}: ${error.message}`);
        return null;
    }
}

// --- Language server ---

async function startLanguageServer() {
    if (!settings().get('languageServer.enabled', true)) {
        return;
    }
    const configured = settings().get('languageServer.path', '');
    const tool = resolveTool('ikizama-lsp', configured);
    if (!tool) {
        serverProblem = `not found: ${toolDescription('ikizama-lsp', configured)}`;
        // Without the server the extension works as before (highlighting, snippets, commands): said once. Not
        // awaited: the activation must not wait for the user to close the message.
        if (!warnedMissingServer) {
            warnedMissingServer = true;
            vscode.window
                .showWarningMessage(
                    'Ikizama: the language server `ikizama-lsp` was not found: no completion, hover or diagnostics ' +
                        'while typing. Set `ikizama.toolsPath` (or `ikizama.languageServer.path`), or add it to the PATH.',
                    'Open Settings')
                .then((choice) => {
                    if (choice === 'Open Settings') {
                        vscode.commands.executeCommand('workbench.action.openSettings', 'ikizama');
                    }
                });
        }
        return;
    }
    output = output || vscode.window.createOutputChannel('Ikizama Language Server', {log: true});
    const command = tool.command;
    const serverOptions = {command, args: [...tool.args, ...libraryArguments(), ...warningArguments()]};
    const clientOptions = {
        documentSelector: LANGUAGES.flatMap((language) => [{scheme: 'file', language}, {scheme: 'untitled', language}]),
        synchronize: {fileEvents: [vscode.workspace.createFileSystemWatcher(SOURCE_FILES),
                                   // T77c: the versions of the projects downloaded.
                                   vscode.workspace.createFileSystemWatcher('**/project.lock')]},
        outputChannel: output,
        // T52: the layout of the formatter (Format Document, format on save).
        initializationOptions: {
            format: {width: settings().get('format.width', 120), indent: settings().get('format.indent', 4)},
        },
    };
    client = new LanguageClient('ikizama', 'Ikizama Language Server', serverOptions, clientOptions);
    try {
        serverProblem = `starting ${command}`;
        await client.start();
        serverProblem = '';
        refreshAllTests();
        projects?.refresh();
    } catch (error) {
        serverProblem = `cannot start ${command}: ${error.message}`;
        output.appendLine(`cannot start ${command}: ${error.message}`);
        vscode.window.showErrorMessage(`Ikizama: the language server did not start: ${error.message}`);
        client = null;
    }
}

async function stopLanguageServer() {
    const running = client;
    client = null;
    if (running) {
        try {
            await running.stop();
        } catch (error) {
            output?.appendLine(`stop: ${error.message}`);
        }
    }
}

async function restartLanguageServer() {
    await stopLanguageServer();
    warnedMissingServer = false;
    await startLanguageServer();
}

function languageServerRunning() {
    return client !== null && client.state === State.Running;
}

// --- Run and compile (T49) ---

// T85: the limits of the programs run, from the settings (none by default).
function limitArguments() {
    const limits = [['--max-steps', settings().get('run.maxSteps')], ['--max-memory', settings().get('run.maxMemory')],
                    ['--timeout', settings().get('run.timeout')]];
    return limits.filter(([, value]) => value).map(([name, value]) => `${name}=${value}`);
}

// T93: the options of a program that writes its profile in a file; T94: with its memory, and what the panel follows while it
// runs.
function profileArguments(file) {
    if (!file) {
        return [];
    }
    const {memory, live} = profileFiles(file);
    return ['--profile', file, '--profile-memory', memory, '--profile-live', live, ...settings().get('profile.arguments', [])];
}

// A task that runs a tool in the directory of the file, so that the diagnostics show paths relative to it (the
// problem matcher resolves them from there). With the language server running, its diagnostics are the ones of the
// files: the tasks report only the runtime errors (`$ikizama-runtime`), not the compilation diagnostics twice.
// T93: with `profile`, a file, the program run writes there where it spends its time.
function makeTask(command, file, profile) {
    const extra = settings().get('compilerArguments', []);
    const name = path.basename(file);
    const cwd = path.dirname(file);
    const libraries = libraryArguments(file);
    // T69: what the program may access.
    const permissions = settings().get('permissions', []);
    let args = command === 'run' ? ['run', '--color', 'never', ...libraries, ...permissions, ...limitArguments(),
                                    ...profileArguments(profile), ...extra, name]
                                 : ['--color', 'never', ...libraries, ...extra, name];
    let tool = resolveTool(command === 'run' ? 'ikizama-dev' : 'ikizamac') ||
               {command: toolPath(command === 'run' ? 'ikizama-dev' : 'ikizamac'), args: []};
    // U11: an application of the GUI runs in ikizama-gui (which has the module ui; no warning options). U32: with the hot
    // reload of U31, the changes of its files are seen in its windows (`ikizama.gui.watch`).
    const gui = command === 'run' && fileImportsUi(file) ? resolveGui() : null;
    if (gui) {
        tool = {command: gui, args: []};
        // U37: a program that changes while it is measured says little.
        args = [...(settings().get('gui.watch', true) && !profile ? ['--watch'] : []), ...libraryPathArguments(file),
                ...permissions, ...profileArguments(profile), name];
    }
    const folder = vscode.workspace.getWorkspaceFolder(vscode.Uri.file(file));
    const matcher = languageServerRunning() ? '$ikizama-runtime' : '$ikizama';
    const task = new vscode.Task({type: 'ikizama', command, file, ...(profile ? {profile} : {})},
                                 folder || vscode.TaskScope.Workspace,
                                 `${profile ? 'profile' : command} ${name}`,
                                 'ikizama',
                                 new vscode.ProcessExecution(tool.command, [...tool.args, ...args], {cwd}),
                                 [matcher]);
    task.presentationOptions = {reveal: vscode.TaskRevealKind.Always, clear: true, focus: false};
    return task;
}

// The commands `run`, `compile` and `profile` (T93: `run` with a profile, shown at the end).
async function runOn(action, uri) {
    const command = action === 'profile' ? 'run' : action;
    const document = uri ? await vscode.workspace.openTextDocument(uri) : vscode.window.activeTextEditor?.document;
    if (!isSource(document)) {
        vscode.window.showErrorMessage('Ikizama: open a .iki or .ikui file first.');
        return;
    }
    if (document.isUntitled) {
        vscode.window.showErrorMessage('Ikizama: save the file first.');
        return;
    }
    if (document.isDirty) {
        await document.save();
    }
    if (command === 'run' && fileImportsUi(document.uri.fsPath) && !resolveGui()) {
        vscode.window.showErrorMessage('Ikizama: `ikizama-gui` was not found: it runs the programs that import `ui`. ' +
                                       'Set `ikizama.gui.path` (or `ikizama.toolsPath`), or add it to the PATH.');
        return;
    }
    try {
        // T77c: the main file of an executable of a project: its libraries are built first.
        const own = command === 'run' ? projects.targetOf(document.uri.fsPath, 'executable') : null;
        if (own) {
            await (action === 'profile' ? projects.profile : projects.run)(own.project, own.target);
            return;
        }
        if (action === 'profile') {
            const profile = profiles.newFile(path.basename(document.uri.fsPath));
            await profiles.run(makeTask(command, document.uri.fsPath, profile), profile);
            return;
        }
        await vscode.tasks.executeTask(makeTask(command, document.uri.fsPath));
    } catch (error) {
        vscode.window.showErrorMessage(`Ikizama: cannot ${action}: ${error.message}`);
    }
}

// --- Debugger ---

// The debug adapter ikizama-dap, started by VS Code for each debug session.
const debugAdapterFactory = {
    createDebugAdapterDescriptor(session) {
        // T80: the runner of an application (`"debugAdapter": ["ikizama-gui", "--dap"]` in launch.json, or the settings),
        // which runs the program with its own native modules.
        const custom = session?.configuration?.debugAdapter;
        if (Array.isArray(custom) && custom.length > 0) {
            const command = findExecutable(custom[0]) ||
                            (path.extname(custom[0]) ? null : findExecutable(executableName(custom[0])));
            if (!command) {
                throw new Error(`Ikizama: the debug adapter \`${custom[0]}\` of launch.json was not found.`);
            }
            return new vscode.DebugAdapterExecutable(command, custom.slice(1));
        }
        // U11: an application of the GUI is debugged by ikizama-gui.
        const {target, project} = session?.configuration ?? {};
        // T77c: of an executable of a project, its main file; the relative paths of the program are the ones of
        // `ikizama-build run`.
        const program = target ? projects.find(project, target)?.target.sources[0] : session?.configuration?.program;
        const options = target && fs.existsSync(project) ? {cwd: folderOfProject(project)} : undefined;
        if (program && fileImportsUi(program)) {
            const gui = resolveGui();
            if (!gui) {
                throw new Error('Ikizama: `ikizama-gui` was not found: it debugs the programs that import `ui`. ' +
                                'Set `ikizama.gui.path` (or `ikizama.toolsPath`), or add it to the PATH.');
            }
            return new vscode.DebugAdapterExecutable(gui, ['--dap', ...libraryPathArguments(target ? null : program)],
                                                     options);
        }
        const configured = settings().get('debugAdapter.path', '');
        if (configured && path.basename(configured, path.extname(configured)) !== 'ikizama-dap') {
            const command = findExecutable(configured);
            if (!command) {
                throw new Error(`Ikizama: the debug adapter \`${configured}\` was not found.`);
            }
            return new vscode.DebugAdapterExecutable(command, settings().get('debugAdapter.arguments', []));
        }
        const tool = resolveTool('ikizama-dap', configured);
        if (!tool) {
            throw new Error(`Ikizama: the debugger \`ikizama-dap\` was not found (${toolDescription('ikizama-dap', configured)}). ` +
                            'Set `ikizama.toolsPath` (or `ikizama.debugAdapter.path`), or add it to the PATH.');
        }
        return new vscode.DebugAdapterExecutable(tool.command,
                                                 [...tool.args, ...libraryArguments(target ? null : program),
                                                  ...warningArguments()],
                                                 options);
    },
};

// T77c: the folder of a project given by its folder or by its file.
function folderOfProject(project) {
    return path.basename(project) === 'project.iki' ? path.dirname(project) : project;
}

// T77c: what debugs a file: its project's executable when it is its main file, or, for F5 (chosen), the executable of the
// status bar for a file of the project that is not a program of its own; else the file.
function configurationOf(file, chosen) {
    const own = projects.targetOf(file, 'executable');
    if (own) {
        return projects.debugConfiguration(own.project, own.target);
    }
    const project = chosen && !projects.targetOf(file, 'test') ? projects.projectOf(file) : null;
    const target = project && projects.chosenTarget(project);
    return target ? projects.debugConfiguration(project, target)
                  : {type: 'ikizama', request: 'launch', name: 'Debug File', program: file};
}

// T69: `--allow-read=data,/tmp` with its relative paths made absolute against folder (the paths of read and write).
function absolutePermissions(options, folder) {
    return options.map((option) => {
        const match = /^(--allow-(?:read|write))=(.+)$/.exec(option);
        if (!match) {
            return option;
        }
        return `${match[1]}=${match[2].split(',').map((target) => path.resolve(folder, target)).join(',')}`;
    });
}

// F5 without a launch.json: the file of the editor (T77c: or its project).
const debugConfigurationProvider = {
    resolveDebugConfiguration(folder, configuration) {
        if (!configuration.type && !configuration.request && !configuration.name) {
            const document = vscode.window.activeTextEditor?.document;
            if (isSource(document)) {
                configuration = configurationOf(document.uri.fsPath, true);
            }
        }
        if (!configuration.program && !configuration.target) {
            vscode.window.showErrorMessage('Ikizama: open a .iki or .ikui file to debug, or set `program` (or `target`, ' +
                                           'an executable of a project) in launch.json.');
            return undefined;
        }
        return configuration;
    },
    // T69: the permissions of the setting when the configuration gives none (once `${file}` is the path of the program).
    // The adapter resolves relative paths against its current folder: the ones of the setting are made relative to the
    // folder of the program, as for Run File.
    resolveDebugConfigurationWithSubstitutedVariables(folder, configuration) {
        // T77c: the project of a target: absolute; without one, the folder of the workspace.
        if (configuration.target) {
            const base = (folder ?? vscode.workspace.workspaceFolders?.[0])?.uri.fsPath ?? '';
            configuration.project = folderOfProject(path.resolve(base, configuration.project ?? '.'));
        }
        if (!Array.isArray(configuration.permissions)) {
            configuration.permissions = absolutePermissions(settings().get('permissions', []),
                                                            configuration.target ? configuration.project
                                                                                 : path.dirname(configuration.program));
        }
        // T94: the memory, for the panel of the profile.
        configuration.memory ??= settings().get('debug.memory', true);
        return configuration;
    },
};

async function debugFile(uri) {
    const document = uri ? await vscode.workspace.openTextDocument(uri) : vscode.window.activeTextEditor?.document;
    if (!isSource(document) || document.isUntitled) {
        vscode.window.showErrorMessage('Ikizama: open a saved .iki or .ikui file first.');
        return false;
    }
    if (document.isDirty) {
        await document.save();
    }
    return vscode.debug.startDebugging(vscode.workspace.getWorkspaceFolder(document.uri),
                                       configurationOf(document.uri.fsPath, false));
}

// T53b: edit and continue. The changes of the saved files go to the paused program of the active Ikizama debug session
// (the custom request `applyChanges` of ikizama-dap); quiet: from a save (a program that runs is not an error then).
async function applyChanges(quiet = false) {
    const session = vscode.debug.activeDebugSession;
    if (!session || session.type !== 'ikizama') {
        if (!quiet) {
            vscode.window.showErrorMessage('Ikizama: no Ikizama program is being debugged.');
        }
        return undefined;
    }
    try {
        const result = await session.customRequest('applyChanges');
        const changed = result?.changed ?? [];
        vscode.window.setStatusBarMessage(changed.length > 0 ? `Ikizama: applied the changes (${changed.join(', ')})`
                                                             : 'Ikizama: no change to apply', 5000);
        return result;
    } catch (error) {
        const message = error?.message ?? String(error);
        if (quiet && message.startsWith('pause the program')) {
            vscode.window.setStatusBarMessage('Ikizama: pause the program to apply the changes', 5000);
            return undefined;
        }
        // The diagnostics are in the Debug Console.
        vscode.window.showErrorMessage(`Ikizama: ${message}`);
        return undefined;
    }
}

function onSaved(document) {
    if (document.languageId === 'ikizama' && settings().get('debug.applyChangesOnSave', true) &&
        vscode.debug.activeDebugSession?.type === 'ikizama') {
        applyChanges(true);
    }
}

// T66: every safe fix of a file (uri), or of the workspace, made by the language server, which knows the texts not saved
// too. The changes are left in the editors, not saved: one Undo takes the ones of a file back.
async function fixAll(uri) {
    if (!languageServerRunning()) {
        vscode.window.showErrorMessage('Ikizama: the fixes need the language server, which is not running.');
        return undefined;
    }
    const code2Protocol = client.code2ProtocolConverter;
    const params = uri ? {textDocument: {uri: code2Protocol.asUri(uri)}} : {};
    try {
        const result = await vscode.window.withProgress(
            {location: vscode.ProgressLocation.Window, title: 'Ikizama: fixing the problems'},
            () => client.sendRequest('ikizama/fixAll', params));
        if (result.fixed === 0) {
            vscode.window.setStatusBarMessage('Ikizama: no problem with a safe fix', 5000);
            return result;
        }
        if (!await vscode.workspace.applyEdit(await client.protocol2CodeConverter.asWorkspaceEdit(result.edit))) {
            throw new Error('the editor refused the changes');
        }
        const problems = result.fixed === 1 ? '1 problem' : `${result.fixed} problems`;
        const files = result.files === 1 ? '1 file' : `${result.files} files`;
        vscode.window.setStatusBarMessage(`Ikizama: fixed ${problems} in ${files}`, 5000);
        return result;
    } catch (error) {
        vscode.window.showErrorMessage(`Ikizama: cannot fix the problems: ${error?.message ?? error}`);
        return undefined;
    }
}

function fixFile(uri) {
    const document = vscode.window.activeTextEditor?.document;
    if (!uri && !isSource(document)) {
        vscode.window.showErrorMessage('Ikizama: open an .iki or .ikui file first.');
        return undefined;
    }
    return fixAll(uri ?? document.uri);
}

// --- Tests (T54) ---

// The Test panel: a file item per .iki or .ikui file that has tests, a test item per `#[test]` function (id: the URI and the
// function with its namespaces). The language server finds them (the request `ikizama/tests`), in the open documents
// as they are typed and in the files of the workspace that contain `#[test`; `ikizama-dev test --format json` runs
// them.
let testController = null;
// The outcomes of the last run, by test id (for the tests of the extension).
const testOutcomes = new Map();
const pendingRefresh = new Map();

function fileTestId(uri) {
    return uri.toString();
}

// The function of a test item (its id after the one of its file).
function testFunction(item) {
    return item.id.substring(item.parent.id.length + 1);
}

function testRange(range) {
    return new vscode.Range(range.start.line, range.start.character, range.end.line, range.end.character);
}

// The tests of a file again, from the language server: its item is created, updated or removed.
async function refreshTests(uri) {
    if (!testController || uri.scheme !== 'file' || !['.iki', '.ikui'].includes(path.extname(uri.fsPath))) {
        return;
    }
    if (!languageServerRunning()) {
        return;
    }
    let found;
    try {
        found = await client.sendRequest('ikizama/tests', {textDocument: {uri: client.code2ProtocolConverter.asUri(uri)}});
    } catch (error) {
        output?.appendLine(`tests of ${uri.fsPath}: ${error.message}`);
        return;
    }
    const id = fileTestId(uri);
    if (!Array.isArray(found) || found.length === 0) {
        testController.items.delete(id);
        return;
    }
    let file = testController.items.get(id);
    if (!file) {
        file = testController.createTestItem(id, vscode.workspace.asRelativePath(uri, false), uri);
        testController.items.add(file);
    }
    file.children.replace(found.map((test) => {
        const item = testController.createTestItem(`${id}#${test.function}`, test.name, uri);
        item.description = test.name !== test.function ? test.function : undefined;
        item.range = new vscode.Range(testRange(test.selectionRange).start, testRange(test.range).end);
        return item;
    }));
}

// After a pause of the typing.
function refreshTestsSoon(uri) {
    const key = uri.toString();
    clearTimeout(pendingRefresh.get(key));
    pendingRefresh.set(key, setTimeout(() => {
        pendingRefresh.delete(key);
        refreshTests(uri);
    }, 500));
}

// The files of the workspace that may have tests (their text has `#[test`), and the open documents.
async function refreshAllTests() {
    if (!testController || !languageServerRunning()) {
        return;
    }
    const files = await vscode.workspace.findFiles(SOURCE_FILES, '**/{node_modules,.git}/**', 2000);
    const uris = new Map(files.map((uri) => [uri.toString(), uri]));
    for (const document of vscode.workspace.textDocuments) {
        if (isSource(document) && document.uri.scheme === 'file') {
            uris.set(document.uri.toString(), document.uri);
        }
    }
    for (const uri of uris.values()) {
        const open = vscode.workspace.textDocuments.find((document) => document.uri.toString() === uri.toString());
        let text = open?.getText();
        if (text === undefined) {
            try {
                text = fs.readFileSync(uri.fsPath, 'utf8');
            } catch {
                continue;
            }
        }
        if (text.includes('#[test')) {
            await refreshTests(uri);
        }
        else {
            testController.items.delete(fileTestId(uri));
        }
    }
}

// The test items of a request, by file: [file item, the tests to run or null for all of them].
function testsToRun(request) {
    const byFile = new Map();
    const excluded = new Set((request.exclude ?? []).map((item) => item.id));
    const add = (item) => {
        if (excluded.has(item.id)) {
            return;
        }
        const file = item.parent ?? item;
        if (excluded.has(file.id)) {
            return;
        }
        const entry = byFile.get(file.id) ?? {file, tests: new Map()};
        byFile.set(file.id, entry);
        if (item.parent) {
            entry.tests.set(item.id, item);
        }
        else {
            item.children.forEach((child) => !excluded.has(child.id) && entry.tests.set(child.id, child));
        }
    };
    if (request.include) {
        request.include.forEach(add);
    }
    else {
        testController.items.forEach(add);
    }
    return [...byFile.values()].filter((entry) => entry.tests.size > 0);
}

// A message of a failure: the error's text, at its place when it has one (a path relative to the folder of the file).
function testMessage(error, folder) {
    const message = new vscode.TestMessage(error.text || error.message || 'failed');
    if (error.file && error.line) {
        const position = new vscode.Position(error.line - 1, Math.max(0, (error.column ?? 1) - 1));
        message.location = new vscode.Location(vscode.Uri.file(path.resolve(folder, error.file)), position);
    }
    return message;
}

function terminalText(text) {
    return text.replace(/\r?\n/g, '\r\n');
}

// The runner of the tests of a file: `ikizama-dev`, or `ikizama-gui` for an application of the GUI (U12), whose tests
// use its windows; {name, command, args, options}, or {name, problem} when it is not found.
function testTool(file) {
    if (fileImportsUi(file)) {
        const gui = resolveGui();
        return gui ? {name: 'ikizama-gui', command: gui, args: [], options: libraryPathArguments(file)}
                   : {name: 'ikizama-gui', problem: '`ikizama-gui`, which runs the tests of the applications of the GUI, ' +
                          'was not found: set `ikizama.gui.path` (or `ikizama.toolsPath`), or add it to the PATH.'};
    }
    const tool = resolveTool('ikizama-dev');
    return tool ? {name: 'ikizama-dev', ...tool, options: [...libraryArguments(file), ...warningArguments()]}
                : {name: 'ikizama-dev', problem: `\`ikizama-dev\` was not found (${toolDescription('ikizama-dev')}): set ` +
                       '`ikizama.toolsPath`, or add it to the PATH.'};
}

// U12: the files that a failure left (the screenshot, the tree, the log), with paths that the terminal opens.
function artifactsText(result, folder) {
    return (result.artifacts ?? []).map((file) => `  ${path.resolve(folder, file)}\n`).join('');
}

// T77c: builds the libraries of the test target of a file; what went wrong, or an empty text.
function buildLibrariesOf(file) {
    const own = projects.targetOf(file, 'test');
    if (!own) {
        return Promise.resolve('');
    }
    const tool = resolveTool('ikizama-build');
    if (!tool) {
        return Promise.resolve(`\`ikizama-build\` was not found (${toolDescription('ikizama-build')}): set ` +
                               '`ikizama.toolsPath`, or add it to the PATH.');
    }
    const args = [...tool.args, 'build', own.target.name, '--project', own.project.root, '--color', 'never',
                  ...libraryArguments(), ...warningArguments()];
    return new Promise((resolve) => {
        childProcess.execFile(tool.command, args, {cwd: own.project.root, maxBuffer: 1 << 24}, (error, stdout, stderr) =>
            resolve(error ? stderr || error.message : ''));
    });
}

// Runs the tests of one file with `ikizama-dev test --format json` (or `ikizama-gui test`) and reports what happened.
async function runTestFile(run, entry, bless, token) {
    const uri = entry.file.uri;
    const folder = path.dirname(uri.fsPath);
    const tool = testTool(uri.fsPath);
    const tests = [...entry.tests.values()];
    tests.forEach((item) => run.started(item));
    if (tool.problem) {
        const message = new vscode.TestMessage(tool.problem);
        tests.forEach((item) => run.errored(item, message));
        return;
    }
    // T77c: a test of a project: the libraries it uses are built first.
    const problem = await buildLibrariesOf(uri.fsPath);
    if (problem) {
        tests.forEach((item) => {
            run.errored(item, new vscode.TestMessage(problem));
            testOutcomes.set(item.id, 'errored');
        });
        return;
    }
    const all = tests.length === entry.file.children.size;
    const args = [...tool.args, 'test', '--format', 'json', '--color', 'never', ...tool.options,
                  ...settings().get('permissions', []), ...(bless ? ['--bless'] : []),
                  ...(all ? [] : tests.flatMap((item) => ['--only', testFunction(item)])), path.basename(uri.fsPath)];
    await new Promise((resolve) => {
        let stdout = '';
        let stderr = '';
        const started = Date.now();
        const child = childProcess.spawn(tool.command, args, {cwd: folder});
        const cancel = token.onCancellationRequested(() => child.kill());
        child.stdout.on('data', (data) => (stdout += data));
        child.stderr.on('data', (data) => (stderr += data));
        const finish = (problem) => {
            cancel.dispose();
            if (token.isCancellationRequested) {
                tests.forEach((item) => run.skipped(item));
                resolve();
                return;
            }
            let report = null;
            try {
                report = problem ? null : JSON.parse(stdout);
            } catch {
                report = null;
            }
            const fileReport = report?.files?.[0];
            if (!fileReport) {
                const message = new vscode.TestMessage(problem || stderr || stdout || `${tool.name} test failed`);
                tests.forEach((item) => run.errored(item, message));
                resolve();
                return;
            }
            if (fileReport.output) {
                run.appendOutput(terminalText(fileReport.output), undefined, entry.file);
            }
            const results = new Map((fileReport.tests ?? []).map((result) => [result.function, result]));
            const duration = (Date.now() - started) / Math.max(1, results.size);
            for (const item of tests) {
                const result = results.get(testFunction(item));
                if (fileReport.error && !result?.outcome) {
                    // The file does not compile, or its top level stopped before the tests.
                    run.errored(item, testMessage(fileReport.error, folder));
                    testOutcomes.set(item.id, 'errored');
                    continue;
                }
                if (!result || !result.outcome) {
                    run.skipped(item);
                    testOutcomes.set(item.id, 'skipped');
                    continue;
                }
                if (result.output) {
                    run.appendOutput(terminalText(result.output), undefined, item);
                }
                const artifacts = artifactsText(result, folder);
                if (artifacts) {
                    run.appendOutput(terminalText(`${item.label}: what the failure left\n${artifacts}`), undefined, item);
                }
                testOutcomes.set(item.id, result.outcome);
                if (result.outcome === 'passed') {
                    run.passed(item, duration);
                }
                else if (result.outcome === 'failed') {
                    run.failed(item, testMessage(result.error ?? {}, folder), duration);
                }
                else {
                    run.errored(item, testMessage(result.error ?? {}, folder), duration);
                }
            }
            resolve();
        };
        child.on('error', (error) => finish(`cannot start ${tool.command}: ${error.message}`));
        child.on('close', () => finish(null));
    });
}

async function runTests(request, token, bless) {
    const run = testController.createTestRun(request);
    try {
        const entries = testsToRun(request);
        for (const entry of entries) {
            entry.tests.forEach((item) => run.enqueued(item));
        }
        for (const entry of entries) {
            if (token.isCancellationRequested) {
                break;
            }
            const document = vscode.workspace.textDocuments.find(
                (candidate) => candidate.uri.toString() === entry.file.uri.toString());
            if (document?.isDirty) {
                await document.save();
            }
            await runTestFile(run, entry, bless, token);
        }
    } finally {
        run.end();
    }
}

function setUpTests(context) {
    testController = vscode.tests.createTestController('ikizama', 'Ikizama');
    testController.refreshHandler = () => refreshAllTests();
    testController.createRunProfile('Run', vscode.TestRunProfileKind.Run,
                                    (request, token) => runTests(request, token, false), true);
    // T44f: the snapshots that are new or different are written (`ikizama-dev test --bless`).
    testController.createRunProfile('Run and Update Snapshots', vscode.TestRunProfileKind.Run,
                                    (request, token) => runTests(request, token, true), false);
    const watcher = vscode.workspace.createFileSystemWatcher(SOURCE_FILES);
    context.subscriptions.push(
        testController,
        watcher,
        watcher.onDidCreate((uri) => refreshTestsSoon(uri)),
        watcher.onDidChange((uri) => refreshTestsSoon(uri)),
        watcher.onDidDelete((uri) => testController.items.delete(fileTestId(uri))),
        vscode.workspace.onDidOpenTextDocument((document) => isSource(document) && refreshTestsSoon(document.uri)),
        vscode.workspace.onDidChangeTextDocument((event) => isSource(event.document) &&
                                                            event.contentChanges.length > 0 &&
                                                            refreshTestsSoon(event.document.uri)));
}

async function activate(context) {
    extensionDirectory = context.extensionPath;
    extensionContext = context;
    // T54: a zip may lose the permissions of the bundled tool.
    const bundled = bundledTool();
    if (bundled && process.platform !== 'win32') {
        try {
            fs.chmodSync(bundled, 0o755);
        } catch (error) {
            // A read-only installation keeps its permissions.
        }
    }
    // T93.
    const profilePanel = new ProfilePanel(context);
    profiles = setUpProfiles(context, {runToEnd: (task) => projects.runToEnd(task), panel: profilePanel});
    setUpDebugMemory(context, profilePanel);
    projects = setUpProjects(context, {client: () => (languageServerRunning() ? client : null), resolveTool, toolPath,
                                       resolveGui, settings, fileImportsUi, libraryArguments, limitArguments, libraryPathArguments,
                                       makeFileTask: makeTask, profiles, profileArguments, log: (text) => output?.appendLine(text)});
    setUpTests(context);
    // T87. The files of the GUI are written later: asked again when VS Code wants the server.
    const mcp = setUpMcp(context, {resolveTool, settings, version: context.extension.packageJSON.version,
                                   libraryArguments: () => libraryArguments()});
    const preview = setUpPreview(context, {isSource, resolveGui, settings, libraryPathArguments});
    // U36: the visual editor, on the preview and the language server.
    const designer = setUpDesigner(context, {preview, client: () => (languageServerRunning() ? client : null),
                                             output: preview.output});
    context.subscriptions.push(
        vscode.commands.registerCommand('ikizama.runFile', (uri) => runOn('run', uri)),
        vscode.commands.registerCommand('ikizama.profileFile', (uri) => runOn('profile', uri)),
        vscode.commands.registerCommand('ikizama.compileFile', (uri) => runOn('compile', uri)),
        vscode.commands.registerCommand('ikizama.debugFile', debugFile),
        vscode.commands.registerCommand('ikizama.applyChanges', () => applyChanges(false)),
        vscode.commands.registerCommand('ikizama.fixFile', fixFile),
        vscode.commands.registerCommand('ikizama.fixWorkspace', () => fixAll(null)),
        vscode.workspace.onDidSaveTextDocument(onSaved),
        vscode.debug.registerDebugAdapterDescriptorFactory('ikizama', debugAdapterFactory),
        vscode.debug.registerDebugConfigurationProvider('ikizama', debugConfigurationProvider),
        vscode.commands.registerCommand('ikizama.restartLanguageServer', restartLanguageServer),
        // T77c: the tasks of the projects; the ones of type `ikizama` written in tasks.json.
        vscode.tasks.registerTaskProvider('ikizama', {
            provideTasks: () => projects.provideTasks(),
            resolveTask: (task) => {
                const {command, file, profile} = task.definition;
                if (command && !file) {
                    return ['build', 'run', 'test'].includes(command) ? projects.resolveTask(task) : undefined;
                }
                if (!command) {
                    return undefined;
                }
                const resolved = makeTask(command, file, profile);
                return new vscode.Task(task.definition,
                                       task.scope || vscode.TaskScope.Workspace,
                                       resolved.name,
                                       'ikizama',
                                       resolved.execution,
                                       resolved.problemMatchers);
            },
        }),
        // The settings of the server: started again.
        vscode.workspace.onDidChangeConfiguration((event) => {
            if (['ikizama.toolsPath', 'ikizama.gui.path'].some((section) => event.affectsConfiguration(section))) {
                guiNatives = writeGuiNatives();
                guiLibraries = writeGuiLibraries();
            }
            if (['ikizama.toolsPath', 'ikizama.languageServer', 'ikizama.libraryPaths', 'ikizama.natives',
                 'ikizama.compilerArguments', 'ikizama.format', 'ikizama.gui.path'].some(
                    (section) => event.affectsConfiguration(section))) {
                restartLanguageServer();
            }
        }),
        {dispose: stopLanguageServer});
    guiNatives = writeGuiNatives();
    guiLibraries = writeGuiLibraries();
    await startLanguageServer();
    // For the tests (test/suite): whether the server runs.
    // T54: the tests found and the outcomes of the last run.
    return {
        languageServerRunning,
        languageServerProblem: () => serverProblem,
        testController: () => testController,
        testOutcomes,
        bundledTool,
        // T77c.
        projects,
        // T93.
        profiles,
        // T94.
        profilePanel,
        // U32.
        preview,
        // U36.
        designer,
        // T87.
        mcp,
    };
}

function deactivate() {
    return stopLanguageServer();
}

module.exports = {activate, deactivate};
