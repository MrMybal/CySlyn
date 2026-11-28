import { readFile, mkdir, copyFile } from 'node:fs/promises';
import { resolve, dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { spawnSync } from 'node:child_process';

const workspace = dirname(fileURLToPath(import.meta.url));
const toolchain = JSON.parse(await readFile(join(workspace, 'toolchain.json'), 'utf8'));
const toolRoot = process.env.CYDOC_ROOT;
if (!toolRoot) throw new Error('Set CYDOC_ROOT to the built CyDoc v0.2.0 checkout. See .CyDocBuild/README.md.');
const root = resolve(toolRoot);
const pkg = JSON.parse(await readFile(join(root, 'package.json'), 'utf8'));
if (pkg.name !== toolchain.name || pkg.version !== toolchain.version) {
  throw new Error(`Expected CyDoc ${toolchain.version}; found ${pkg.name} ${pkg.version}.`);
}
const revision = spawnSync('git', ['-c', 'safe.directory=' + root, '-C', root, 'rev-parse', 'HEAD'], { encoding: 'utf8' });
if (revision.status !== 0 || revision.stdout.trim() !== toolchain.revision) {
  throw new Error(`Use the official ${toolchain.tag} checkout at ${toolchain.revision}.`);
}
const command = process.argv[2] || 'build';
if (!['build', 'check'].includes(command)) throw new Error('Expected build or check.');
const result = spawnSync(process.execPath, [join(root, 'tools/cli.mjs'), command, join(workspace, 'cydoc.config.json')], {
  cwd: workspace, stdio: 'inherit'
});
if (result.error) throw result.error;
if (result.status !== 0) process.exit(result.status ?? 1);
const notices = resolve(workspace, '../Documentation/DocData/licenses');
await mkdir(notices, { recursive: true });
await copyFile(join(root, 'LICENSE'), join(notices, 'CyDoc-MIT.txt'));
console.log(`CySlyn documentation generated with CyDoc ${pkg.version}.`);
