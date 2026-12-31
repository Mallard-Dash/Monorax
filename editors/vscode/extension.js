// Monorax for VS Code / VSCodium.
//
// Runs the Monorax parser on .rax files and shows its errors in the editor,
// and shows the Orbit and Args keywords (a file's global variables, the
// program's command-line options) in colors of their own.
// The parser prints errors like:
//   [ERROR 1 - Expected }, Got end of file on ln 3]
// and stops at the first one, so there is at most one error per file.
// A file without errors may get warnings (shown as warnings):
//   [WARNING - scroll log is opened but never used: ... on ln 4]

const vscode = require("vscode");
const { execFile } = require("child_process");
const fs = require("fs");
const os = require("os");
const path = require("path");

// An error in a fetched file ends with " in math.rax".
const ERROR_PATTERN = /^\[ERROR (\d+) - Expected (.*), Got (.*) on ln (\d+)(?: in (.+?))?\]$/m;
const WARNING_PATTERN = /^\[WARNING - (.*) on ln (\d+)(?: in (.+?))?\]$/gm;
const DELAY_MS = 300; // wait this long after the last keystroke

let diagnostics;
let timers = new Map(); // document uri -> pending timer
let warnedMissingParser = false;
let checkDir; // private folder for the files being checked, see tempDir

// Orbit and Args start a line at the top level of a file. Each gets its
// theme color (monorax.orbitForeground, monorax.argsForeground: see
// package.json, which also gives their defaults) and bold, whatever the
// color theme does with the grammar's scopes.
const BLOCKS = [
    { pattern: /^[ \t]*(Orbit)\b/gm, color: "monorax.orbitForeground" },
    { pattern: /^[ \t]*(Args)\b/gm, color: "monorax.argsForeground" },
];

function decorateOrbits(editor) {
    if (!editor || editor.document.languageId !== "monorax") {
        return;
    }
    const on = vscode.workspace.getConfiguration("monorax").get("highlightOrbit");
    const doc = editor.document;
    const text = doc.getText();
    for (const block of BLOCKS) {
        const ranges = [];
        let m;
        block.pattern.lastIndex = 0;
        while (on && (m = block.pattern.exec(text)) !== null) {
            const start = m.index + m[0].length - m[1].length;
            ranges.push(new vscode.Range(doc.positionAt(start),
                                         doc.positionAt(start + m[1].length)));
        }
        editor.setDecorations(block.decoration, ranges);
    }
}

function activate(context) {
    diagnostics = vscode.languages.createDiagnosticCollection("monorax");
    context.subscriptions.push(diagnostics);

    for (const block of BLOCKS) {
        block.decoration = vscode.window.createTextEditorDecorationType({
            color: new vscode.ThemeColor(block.color),
            fontWeight: "bold",
        });
        context.subscriptions.push(block.decoration);
    }
    context.subscriptions.push(
        vscode.window.onDidChangeActiveTextEditor(decorateOrbits),
        vscode.window.onDidChangeVisibleTextEditors(editors => editors.forEach(decorateOrbits)),
        vscode.workspace.onDidChangeTextDocument(event => {
            vscode.window.visibleTextEditors
                .filter(editor => editor.document === event.document)
                .forEach(decorateOrbits);
        })
    );
    vscode.window.visibleTextEditors.forEach(decorateOrbits);

    context.subscriptions.push(
        vscode.workspace.onDidOpenTextDocument(doc => check(doc)),
        vscode.workspace.onDidSaveTextDocument(doc => check(doc)),
        vscode.workspace.onDidChangeTextDocument(event => {
            if (vscode.workspace.getConfiguration("monorax").get("checkWhileTyping")) {
                schedule(event.document);
            }
        }),
        vscode.workspace.onDidCloseTextDocument(doc => {
            diagnostics.delete(doc.uri);
        }),
        vscode.workspace.onDidChangeConfiguration(event => {
            if (event.affectsConfiguration("monorax")) {
                warnedMissingParser = false;
                vscode.workspace.textDocuments.forEach(check);
                vscode.window.visibleTextEditors.forEach(decorateOrbits);
            }
        })
    );

    // Check files that were already open before the extension started.
    vscode.workspace.textDocuments.forEach(check);
}

function schedule(doc) {
    if (doc.languageId !== "monorax") {
        return;
    }
    const key = doc.uri.toString();
    clearTimeout(timers.get(key));
    timers.set(key, setTimeout(() => {
        timers.delete(key);
        check(doc);
    }, DELAY_MS));
}

// Where the parser is: the path in the settings; if it isn't there, the
// build/ folder of the Monorax this file is in (when the extension runs
// from Monorax's own folder), or of the monorax command in ~/.local/bin. So
// a program in any folder is checked, not only when Monorax's is open.
// Gives the path from the settings when none exists.
function findParser(doc) {
    const candidates = [parserPath(doc)];
    const starts = [path.join(__dirname, "package.json"),
                    path.join(os.homedir(), ".local", "bin", "monorax")];
    const up = [["..", ".."], [".."]];  // to Monorax's folder
    starts.forEach((start, i) => {
        try {
            const folder = path.dirname(fs.realpathSync(start));
            candidates.push(path.join(folder, ...up[i], "build", "parser"));
        } catch (e) { /* not there */ }
    });
    return candidates.find(p => fs.existsSync(p)) || candidates[0];
}

function parserPath(doc) {
    const configured = vscode.workspace.getConfiguration("monorax").get("parserPath");
    const folder = vscode.workspace.getWorkspaceFolder(doc.uri);
    const root = folder ? folder.uri.fsPath : path.dirname(doc.uri.fsPath);
    return configured.replace("${workspaceFolder}", root);
}

function check(doc) {
    if (doc.languageId !== "monorax") {
        return;
    }

    const parser = findParser(doc);
    if (!fs.existsSync(parser)) {
        if (!warnedMissingParser) {
            warnedMissingParser = true;
            vscode.window.showWarningMessage(
                `Monorax: parser not found at ${parser}. Compile any program ` +
                "with bin/monorax to build it, or set monorax.parserPath."
            );
        }
        return;
    }

    // The parser reads a file, so give it the editor's current text
    // (which may not be saved yet) through a temporary file.
    const version = doc.version;
    const tmp = path.join(tempDir(), `check-${hash(doc.uri.toString())}.rax`);
    fs.writeFileSync(tmp, doc.getText());

    // The copy is checked somewhere else, so tell the parser where the real
    // file is: files it fetches are looked for next to it.
    const args = doc.uri.scheme === "file" ? ["--search", path.dirname(doc.uri.fsPath), tmp] : [tmp];

    execFile(parser, args, { timeout: 5000 }, (error, stdout, stderr) => {
        fs.unlink(tmp, () => {});

        // The user kept typing while we checked: a newer check will follow.
        if (doc.isClosed || doc.version !== version) {
            return;
        }

        const match = ERROR_PATTERN.exec(stderr);
        if (!error) {
            diagnostics.set(doc.uri, warningsOf(doc, stderr));
            return;
        }
        if (!match) {
            diagnostics.set(doc.uri, []);
            if (error && stderr.trim()) {
                // Crashed or printed something unexpected: show it as-is.
                diagnostics.set(doc.uri, [new vscode.Diagnostic(
                    new vscode.Range(0, 0, 0, 0), stderr.trim(), vscode.DiagnosticSeverity.Error)]);
            }
            return;
        }

        const [, code, expected, got, lineText, file] = match;
        let range, message = `Expected ${expected}, got ${got}`;
        if (file) {
            // The error is in a fetched file: show it on the fetch line.
            const name = file.replace(/\.rax$/, "");
            const lines = doc.getText().split("\n");
            const at = lines.findIndex(l => new RegExp(`^\\s*fetch\\s+${name}\\b`).test(l));
            range = at >= 0 ? findRange(doc, at, name) : new vscode.Range(0, 0, 0, 0);
            message = `In ${file}, line ${lineText}: ${message}`;
        } else {
            range = findRange(doc, Number(lineText) - 1, got);
        }
        const diagnostic = new vscode.Diagnostic(range, message, vscode.DiagnosticSeverity.Error);
        diagnostic.source = "monorax";
        diagnostic.code = `ERROR ${code}`;
        diagnostics.set(doc.uri, [diagnostic]);
    });
}

// The warnings of a file that compiles, each on its whole line (a
// warning in a fetched file goes on the fetch line, like an error).
function warningsOf(doc, stderr) {
    const list = [];
    for (const [, message, lineText, file] of stderr.matchAll(WARNING_PATTERN)) {
        let line = Number(lineText) - 1;
        let text = message;
        if (file) {
            const name = file.replace(/\.rax$/, "");
            line = doc.getText().split("\n")
                .findIndex(l => new RegExp(`^\\s*fetch\\s+${name}\\b`).test(l));
            text = `In ${file}, line ${lineText}: ${message}`;
        }
        line = Math.max(0, Math.min(line, doc.lineCount - 1));
        const code = doc.lineAt(line);
        const start = code.firstNonWhitespaceCharacterIndex;
        const range = new vscode.Range(line, start, line, code.range.end.character);
        const diagnostic = new vscode.Diagnostic(range, text, vscode.DiagnosticSeverity.Warning);
        diagnostic.source = "monorax";
        diagnostic.code = "WARNING";
        list.push(diagnostic);
    }
    return list;
}

// The parser gives a line but no column, so look for the offending token
// on that line and underline it. Fall back to the whole line.
function findRange(doc, line, got) {
    line = Math.max(0, Math.min(line, doc.lineCount - 1));
    if (got === "end of file") {
        // EOF sits after the last line break: point at the last line with code.
        while (line > 0 && doc.lineAt(line).text.trim() === "") {
            line--;
        }
    }
    const text = doc.lineAt(line).text;
    const end = doc.lineAt(line).range.end;

    if (got === "newline" || got === "end of file") {
        // Point at the end of the code on that line (before any comment).
        const comment = text.indexOf("##");
        const codeEnd = (comment === -1 ? text : text.slice(0, comment)).trimEnd().length;
        const start = Math.max(0, codeEnd - 1);
        return new vscode.Range(line, start, line, Math.max(codeEnd, start + 1));
    }

    const code = text.indexOf("##") === -1 ? text : text.slice(0, text.indexOf("##"));
    const isWord = /^\w+$/.test(got);
    const pattern = isWord
        ? new RegExp(`\\b${got}\\b`)
        : new RegExp(got.replace(/[.*+?^${}()|[\]\\]/g, "\\$&"));
    const found = pattern.exec(code);
    if (found) {
        return new vscode.Range(line, found.index, line, found.index + got.length);
    }

    const firstChar = text.length - text.trimStart().length;
    return new vscode.Range(line, firstChar, end.line, end.character);
}

// A folder only this user can read and write (mkdtemp makes it with mode
// 0700 and a random name), so another user on the machine can't read the
// code being checked or plant a link where the file will be written.
function tempDir() {
    if (!checkDir) {
        checkDir = fs.mkdtempSync(path.join(os.tmpdir(), "monorax-check-"));
    }
    return checkDir;
}

function hash(text) {
    let h = 0;
    for (let i = 0; i < text.length; i++) {
        h = (h * 31 + text.charCodeAt(i)) | 0;
    }
    return (h >>> 0).toString(16);
}

function deactivate() {
    timers.forEach(clearTimeout);
    if (checkDir) {
        fs.rmSync(checkDir, { recursive: true, force: true });
    }
}

module.exports = { activate, deactivate };
