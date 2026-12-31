// T87: the tools of Ikizama for the assistants of VS Code: the server `ikizama-mcp`, registered so that nothing has to be
// written in `.vscode/mcp.json`. VS Code asks the user before it starts it for the first time.
'use strict';

const vscode = require('vscode');

// {resolveTool, settings, version, libraryArguments}
function setUpMcp(context, {resolveTool, settings, version, libraryArguments}) {
    // VS Code 1.101.
    if (!vscode.lm?.registerMcpServerDefinitionProvider || !vscode.McpStdioServerDefinition) {
        return {definitions: () => []};
    }
    const changed = new vscode.EventEmitter();

    // One server, whose folders are the ones of the workspace.
    function definitions() {
        const folders = (vscode.workspace.workspaceFolders || []).filter((folder) => folder.uri.scheme === 'file');
        const tool = resolveTool('ikizama-mcp');
        if (!settings().get('mcp.enabled', true) || folders.length === 0 || !tool) {
            return [];
        }
        const args = [...tool.args, ...folders.map((folder) => `--folder=${folder.uri.fsPath}`), ...libraryArguments(),
                      ...settings().get('mcp.arguments', [])];
        const server = new vscode.McpStdioServerDefinition('Ikizama', tool.command, args, {}, version);
        server.cwd = folders[0].uri;
        return [server];
    }

    context.subscriptions.push(
        changed,
        vscode.workspace.onDidChangeWorkspaceFolders(() => changed.fire()),
        vscode.workspace.onDidChangeConfiguration((event) => {
            if (['ikizama.mcp', 'ikizama.toolsPath', 'ikizama.libraryPaths', 'ikizama.natives'].some(
                    (section) => event.affectsConfiguration(section))) {
                changed.fire();
            }
        }),
        vscode.lm.registerMcpServerDefinitionProvider('ikizama', {
            onDidChangeMcpServerDefinitions: changed.event,
            provideMcpServerDefinitions: definitions,
        }));
    return {definitions};
}

module.exports = {setUpMcp};
