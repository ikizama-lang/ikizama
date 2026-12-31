// T77c: the projects (docs/projects.md of the repository) in VS Code: the language server reads every `project.iki` of
// the workspace (the request `ikizama/project`); from it come the tasks that build, run and test the targets with
// `ikizama-build`, the executable of the status bar (run and debugged by F5 on a file of the project) and what the other
// commands need to know of a file of a project.
'use strict';

const vscode = require('vscode');
const fs = require('fs');
const path = require('path');

const PROJECT_FILE = 'project.iki';
const IGNORED = '**/{node_modules,.git,build}/**';
// The executable chosen of each project, in the state of the workspace.
const CHOSEN = 'ikizama.projectTargets';

// tools: {client(), resolveTool(), toolPath(), resolveGui(), settings(), fileImportsUi(), libraryArguments(), limitArguments(),
// libraryPathArguments(), log()}.
function setUpProjects(context, tools) {
    // By folder: {root, name, version, error, targets: [{name, kind, sources}]}, the sources as paths.
    let projects = new Map();
    let pending = null;
    let refreshing = Promise.resolve();
    const status = vscode.window.createStatusBarItem('ikizama.project', vscode.StatusBarAlignment.Left, 10);
    status.name = 'Ikizama Project';
    status.command = 'ikizama.selectTarget';

    async function read(uri) {
        const client = tools.client();
        if (!client) {
            return null;
        }
        const found = await client.sendRequest('ikizama/project',
                                               {textDocument: {uri: client.code2ProtocolConverter.asUri(uri)}});
        if (!found) {
            return null;
        }
        const pathOf = (text) => client.protocol2CodeConverter.asUri(text).fsPath;
        return {
            root: path.dirname(uri.fsPath),
            name: found.name ?? path.basename(path.dirname(uri.fsPath)),
            version: found.version ?? '',
            error: found.error ?? '',
            targets: (found.targets ?? []).map((target) => ({...target, sources: target.sources.map(pathOf)})),
        };
    }

    async function load() {
        const found = new Map();
        if (tools.client()) {
            for (const uri of await vscode.workspace.findFiles(`**/${PROJECT_FILE}`, IGNORED, 200)) {
                try {
                    const project = await read(uri);
                    if (project) {
                        found.set(project.root, project);
                    }
                } catch (error) {
                    tools.log(`project ${uri.fsPath}: ${error.message}`);
                }
            }
        }
        projects = found;
        showStatus();
    }

    // One at a time; the promise ends when the projects are the ones of now.
    function refresh() {
        refreshing = refreshing.then(load, load);
        return refreshing;
    }

    function refreshSoon() {
        clearTimeout(pending);
        pending = setTimeout(refresh, 500);
    }

    // The project of a file: the one of the nearest folder above it.
    function projectOf(file) {
        for (let folder = path.dirname(file);; folder = path.dirname(folder)) {
            if (projects.has(folder)) {
                return projects.get(folder);
            }
            if (path.dirname(folder) === folder) {
                return null;
            }
        }
    }

    // The target of a kind that lists a file.
    function targetOf(file, kind) {
        const project = projectOf(file);
        const target = project?.targets.find((candidate) => candidate.kind === kind && candidate.sources.includes(file));
        return target ? {project, target} : null;
    }

    function executables(project) {
        return project.targets.filter((target) => target.kind === 'executable');
    }

    // The executable of the status bar: the one chosen, else the first.
    function chosenTarget(project) {
        const name = context.workspaceState.get(CHOSEN, {})[project.root];
        return executables(project).find((target) => target.name === name) ?? executables(project)[0] ?? null;
    }

    function find(root, name) {
        const project = projects.get(path.normalize(root).replace(/[\\/]$/, ''));
        const target = project?.targets.find((candidate) => candidate.name === name);
        return target ? {project, target} : null;
    }

    // The project of the editor, else the only one of the workspace.
    function currentProject() {
        const document = vscode.window.activeTextEditor?.document;
        const own = document?.uri.scheme === 'file' ? projectOf(document.uri.fsPath) : null;
        return own ?? (projects.size === 1 ? [...projects.values()][0] : null);
    }

    function showStatus() {
        const project = currentProject();
        if (!project) {
            status.hide();
            return;
        }
        const target = chosenTarget(project);
        status.text = `$(${project.error ? 'error' : 'package'}) ${project.name}${target ? `: ${target.name}` : ''}`;
        status.tooltip = project.error
            ? `${PROJECT_FILE}: ${project.error}`
            : `Ikizama project ${project.name} ${project.version} (${project.root})` +
              (target ? `\n${target.name}: run and debugged by F5. Click to choose another executable` : '');
        status.show();
    }

    // --- Tasks ---

    function isGui(target) {
        return target.kind === 'executable' && tools.fileImportsUi(target.sources[0]);
    }

    // `ikizama-build <command> [target]` in the folder of the project.
    function makeTask(definition, root, scope) {
        const {command, target, profile} = definition;
        const settings = tools.settings();
        const tool = tools.resolveTool('ikizama-build') || {command: tools.toolPath('ikizama-build'), args: []};
        const args = [...tool.args, command, ...(target ? [target] : []), '--project', root, '--color', 'never',
                      ...tools.libraryArguments(), ...(command === 'build' ? [] : settings.get('permissions', [])),
                      ...(command === 'run' ? [...tools.limitArguments(), ...tools.profileArguments(profile)] : []),
                      ...settings.get('compilerArguments', [])];
        // The language server gives the diagnostics of the open files.
        const matchers = tools.client() ? ['$ikizama-project-closed', '$ikizama-project-runtime'] : ['$ikizama-project'];
        const project = projects.get(root);
        const name = `${profile ? 'profile' : command} ${target ?? 'all'}` + (projects.size > 1 ? ` (${project?.name ?? path.basename(root)})` : '');
        const task = new vscode.Task(definition, scope, name, 'ikizama',
                                     new vscode.ProcessExecution(tool.command, args, {cwd: root}), matchers);
        task.presentationOptions = {reveal: vscode.TaskRevealKind.Always, clear: true, focus: false};
        task.group = command === 'build' ? vscode.TaskGroup.Build : command === 'test' ? vscode.TaskGroup.Test : undefined;
        return task;
    }

    function projectTask(project, command, target, profile) {
        const folder = vscode.workspace.getWorkspaceFolder(vscode.Uri.file(project.root));
        const relative = folder ? path.relative(folder.uri.fsPath, project.root).split(path.sep).join('/') : project.root;
        const definition = {type: 'ikizama', command, ...(target ? {target} : {}), ...(relative ? {project: relative} : {}),
                            ...(profile ? {profile} : {})};
        return makeTask(definition, project.root, folder ?? vscode.TaskScope.Workspace);
    }

    function provideTasks() {
        return [...projects.values()].flatMap((project) => [
            projectTask(project, 'build'),
            ...project.targets.flatMap((target) => {
                if (target.kind === 'test') {
                    return [projectTask(project, 'test', target.name)];
                }
                // An application of the GUI runs in ikizama-gui (**Run File**, run() below).
                return [projectTask(project, 'build', target.name),
                        ...(target.kind === 'executable' && !isGui(target) ? [projectTask(project, 'run', target.name)] : [])];
            }),
        ]);
    }

    // A task of tasks.json: `{"type": "ikizama", "command": "build", "target": "app", "project": "folder"}`.
    function resolveTask(task) {
        const {definition} = task;
        const scope = task.scope ?? vscode.TaskScope.Workspace;
        const base = scope?.uri?.fsPath ?? vscode.workspace.workspaceFolders?.[0]?.uri.fsPath;
        if (!base) {
            return undefined;
        }
        return makeTask(definition, path.resolve(base, definition.project ?? '.'), scope);
    }

    // Runs a task to its end: whether it succeeded.
    async function runToEnd(task) {
        let execution = null;
        const ended = [];
        let finish = null;
        const listener = vscode.tasks.onDidEndTaskProcess((event) => {
            ended.push(event);
            finish?.();
        });
        try {
            execution = await vscode.tasks.executeTask(task);
            return await new Promise((resolve) => {
                finish = () => {
                    const event = ended.find((candidate) => candidate.execution === execution);
                    if (event) {
                        resolve(event.exitCode === 0);
                    }
                };
                finish();
            });
        } finally {
            listener.dispose();
        }
    }

    async function save(project) {
        for (const document of vscode.workspace.textDocuments) {
            if (document.isDirty && document.uri.scheme === 'file' && projectOf(document.uri.fsPath) === project) {
                await document.save();
            }
        }
    }

    // Runs an executable of a project; an application of the GUI is built, then runs in ikizama-gui.
    async function run(project, target) {
        await save(project);
        if (!isGui(target)) {
            await vscode.tasks.executeTask(projectTask(project, 'run', target.name));
            return;
        }
        if (await runToEnd(projectTask(project, 'build', target.name))) {
            await vscode.tasks.executeTask(tools.makeFileTask('run', target.sources[0]));
        }
    }

    // T93: runs an executable and shows where it spent its time.
    async function profile(project, target) {
        await save(project);
        const file = tools.profiles.newFile(target.name);
        if (isGui(target)) {
            // U37: built, then run in ikizama-gui.
            if (await runToEnd(projectTask(project, 'build', target.name))) {
                await tools.profiles.run(tools.makeFileTask('run', target.sources[0], file), file);
            }
            return;
        }
        await tools.profiles.run(projectTask(project, 'run', target.name, file), file);
    }

    function debugConfiguration(project, target) {
        return {type: 'ikizama', request: 'launch', name: `Debug ${target.name}`, target: target.name, project: project.root};
    }

    async function debug(project, target) {
        await save(project);
        return vscode.debug.startDebugging(vscode.workspace.getWorkspaceFolder(vscode.Uri.file(project.root)),
                                           debugConfiguration(project, target));
    }

    // Where the libraries of the project of a file are built, for the tools that do not know the projects.
    function libraryPathArguments(file) {
        const project = projectOf(file);
        return project ? ['--lib-path', path.join(project.root, 'build', 'lib')] : [];
    }

    async function select() {
        const items = [...projects.values()].flatMap((project) => executables(project).map((target) => ({
            label: target.name,
            description: project.name,
            detail: vscode.workspace.asRelativePath(target.sources[0]),
            picked: target === chosenTarget(project),
            project,
        })));
        if (items.length === 0) {
            vscode.window.showInformationMessage('Ikizama: no project of the workspace has an executable.');
            return;
        }
        const item = await vscode.window.showQuickPick(items, {placeHolder: 'The executable to run and debug'});
        if (item) {
            await choose(item.project, item.label);
        }
    }

    async function choose(project, name) {
        await context.workspaceState.update(CHOSEN, {...context.workspaceState.get(CHOSEN, {}), [project.root]: name});
        showStatus();
    }

    // A command on the executable of the status bar.
    function onChosen(action) {
        return async () => {
            const project = currentProject();
            const target = project && chosenTarget(project);
            if (!target) {
                vscode.window.showErrorMessage(project ? `Ikizama: the project ${project.name} has no executable.`
                                                       : 'Ikizama: open a file of a project (a folder with `project.iki`).');
                return undefined;
            }
            try {
                return await action(project, target);
            } catch (error) {
                vscode.window.showErrorMessage(`Ikizama: ${error.message}`);
                return undefined;
            }
        };
    }

    const watcher = vscode.workspace.createFileSystemWatcher('**/{*.iki,*.ikui,project.lock}');
    const changed = (uri) => [PROJECT_FILE, 'project.lock'].includes(path.basename(uri.fsPath)) && refreshSoon();
    context.subscriptions.push(
        status,
        watcher,
        // A new file may be of a target (`build::files()`).
        watcher.onDidCreate(refreshSoon),
        watcher.onDidDelete(refreshSoon),
        watcher.onDidChange(changed),
        vscode.window.onDidChangeActiveTextEditor(showStatus),
        vscode.commands.registerCommand('ikizama.selectTarget', select),
        vscode.commands.registerCommand('ikizama.runTarget', onChosen(run)),
        vscode.commands.registerCommand('ikizama.profileTarget', onChosen(profile)),
        vscode.commands.registerCommand('ikizama.debugTarget', onChosen(debug)),
        vscode.commands.registerCommand('ikizama.buildProject', async () => {
            const project = currentProject();
            if (!project) {
                vscode.window.showErrorMessage('Ikizama: open a file of a project (a folder with `project.iki`).');
                return;
            }
            await save(project);
            await vscode.tasks.executeTask(projectTask(project, 'build'));
        }),
        {dispose: () => clearTimeout(pending)});

    return {
        refresh,
        projects: () => [...projects.values()],
        projectOf,
        targetOf,
        chosenTarget,
        choose,
        find,
        provideTasks,
        resolveTask,
        run,
        runToEnd,
        profile,
        debug,
        debugConfiguration,
        libraryPathArguments,
        // For the tests.
        status,
    };
}

module.exports = {setUpProjects};
