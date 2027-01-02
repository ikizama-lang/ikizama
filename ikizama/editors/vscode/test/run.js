// End-to-end tests of the extension (T54a): VS Code is downloaded (or IKIZAMA_VSCODE is used) and started with this
// extension, the workspace test/workspace, the language server IKIZAMA_LSP (the ikizama-lsp executable to test), the
// debug adapter IKIZAMA_DAP (T53) and IKIZAMA_DEV (T54: the tests; by default the ikizama-dap and ikizama-dev of the
// same build or installation). Three runs: with the tools of the settings, without the language server (T49), and with
// ikizama-dev bundled in bin/ as in a platform package (T54: copied there for the run). U32: a fourth one with IKIZAMA_GUI
// (by default the ikizama-gui of the same build, when it was built), the preview of the components, headless.
//
//   IKIZAMA_LSP=<build>/src/apps/ikizama-lsp/ikizama-lsp npm test
//
// On Linux without a display: xvfb-run -a npm test. IKIZAMA_TEST_SUITES=gui,bundled runs only those (U36).
'use strict';

const fs = require('fs');
const os = require('os');
const path = require('path');
const {runTests} = require('@vscode/test-electron');

// On Windows the processes of VS Code can hold their files for a moment after its end (EBUSY): it is tried again for some
// seconds.
function remove(folder) {
    fs.rmSync(folder, {recursive: true, force: true, maxRetries: 10, retryDelay: 200});
}

async function main() {
    // Started from a terminal of VS Code, the environment would make the VS Code of the tests run as plain Node.js.
    delete process.env.ELECTRON_RUN_AS_NODE;
    const server = process.env.IKIZAMA_LSP;
    if (!server || !fs.existsSync(server)) {
        console.error('IKIZAMA_LSP must be the path of the ikizama-lsp executable to test');
        process.exit(2);
    }
    const exe = process.platform === 'win32' ? '.exe' : '';
    const sibling = (name) => path.resolve(process.env[`IKIZAMA_${name.substring('ikizama-'.length).toUpperCase()}`] ||
                                           [path.join(path.dirname(server), name + exe),
                                            path.join(path.dirname(server), '..', name, name + exe)]
                                               .find((candidate) => fs.existsSync(candidate)) ||
                                           name);
    const adapter = sibling('ikizama-dap');
    const dev = sibling('ikizama-dev');
    for (const [variable, file] of [['IKIZAMA_DAP', adapter], ['IKIZAMA_DEV', dev]]) {
        if (!fs.existsSync(file)) {
            console.error(`${variable} must be the path of the ${path.basename(file)} executable to test`);
            process.exit(2);
        }
    }
    const gui = path.resolve(process.env.IKIZAMA_GUI || path.join(path.dirname(server), '..', '..', '..', '..', 'gui',
                                                                 'apps', 'ikizama-gui', 'ikizama-gui' + exe));
    const extension = path.resolve(__dirname, '..');
    const bundled = path.join(extension, 'bin', 'ikizama-dev' + exe);
    const suites = [
        ['withServer',
         {'ikizama.languageServer.path': path.resolve(server), 'ikizama.debugAdapter.path': adapter,
          'ikizama.toolsPath': path.dirname(dev),
          // U19: the module ui of the components (the one of the tests of the language).
          'ikizama.natives': [path.resolve(__dirname, 'workspace', 'natives')]}],
        ['withoutServer',
         {'ikizama.languageServer.path': path.join(os.tmpdir(), 'no-ikizama-lsp'), 'ikizama.debugAdapter.path': adapter}],
        ['bundled', {}],
    ];
    if (fs.existsSync(gui)) {
        suites.push(['gui',
                     {'ikizama.languageServer.path': path.resolve(server), 'ikizama.toolsPath': path.dirname(dev),
                      'ikizama.gui.path': gui, 'ikizama.preview.arguments': ['--headless'],
                      // U37: the application profiled.
                      'ikizama.profile.arguments': ['--headless']}]);
    }
    else {
        console.log(`no ikizama-gui (${gui}): the preview is not tested (IKIZAMA_GUI)`);
    }
    const only = (process.env.IKIZAMA_TEST_SUITES || '').split(',').filter(Boolean);
    for (const [suite, userSettings] of suites.filter(([name]) => only.length === 0 || only.includes(name))) {
        if (suite === 'bundled') {
            fs.mkdirSync(path.dirname(bundled), {recursive: true});
            fs.copyFileSync(dev, bundled);
            // Windows: the ICU DLLs next to it, as in the package.
            for (const file of fs.readdirSync(path.dirname(dev)).filter((name) => name.toLowerCase().endsWith('.dll'))) {
                fs.copyFileSync(path.join(path.dirname(dev), file), path.join(path.dirname(bundled), file));
            }
        }
        // A profile of its own: the settings of the user are not touched, the server is the one to test.
        const userData = fs.mkdtempSync(path.join(os.tmpdir(), 'ikizama-vscode-test-'));
        fs.mkdirSync(path.join(userData, 'User'), {recursive: true});
        fs.writeFileSync(path.join(userData, 'User', 'settings.json'), JSON.stringify(userSettings, null, 2));
        try {
            await runTests({
                vscodeExecutablePath: process.env.IKIZAMA_VSCODE || undefined,
                extensionDevelopmentPath: extension,
                extensionTestsPath: path.resolve(__dirname, 'suite', 'index.js'),
                extensionTestsEnv: {IKIZAMA_TEST_SUITE: suite},
                // IKIZAMA_VSCODE_ARGUMENTS: more arguments of VS Code (`--ozone-platform=headless`: no window on
                // Linux).
                launchArgs: [path.resolve(__dirname, 'workspace'), '--user-data-dir', userData, '--disable-extensions',
                             '--disable-workspace-trust',
                             ...(process.env.IKIZAMA_VSCODE_ARGUMENTS || '').split(' ').filter(Boolean)],
            });
        } catch (error) {
            console.error(`the tests ${suite} failed: ${error}`);
            process.exitCode = 1;
        } finally {
            try {
                remove(userData);
            } catch (error) {
                // A temporary folder left behind says nothing about the extension.
                console.warn(`${userData} is not removed: ${error}`);
            }
            if (suite === 'bundled') {
                remove(path.dirname(bundled));
            }
        }
    }
}

main();
