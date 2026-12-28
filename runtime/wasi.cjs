const { WASI } = require('node:wasi');
const fs = require('node:fs');
const args = process.argv.slice(2);
const env = Object.create(null);
const preopens = Object.create(null);
let argv0;
function fail(message) {
  console.error('flua: ' + message);
  process.exit(2);
}
while (args[0]?.startsWith('-')) {
  const flag = args.shift();
  if (flag === '--') break;
  const value = args.shift();
  if (!value) fail('expected a value after ' + flag);
  if (flag === '--argv0') {
    argv0 = value;
  } else if (flag === '--dir') {
    if (preopens['.']) fail('specify a single working directory with --dir');
    if (!fs.statSync(value, {throwIfNoEntry: false})?.isDirectory())
      fail('not a directory: ' + value);
    preopens['.'] = fs.realpathSync(value);
  } else if (flag === '--env') {
    const separator = value.indexOf('=');
    if (separator < 1) fail('--env expects NAME=VALUE');
    env[value.slice(0, separator)] = value.slice(separator + 1);
  } else fail('unknown WASI option ' + flag);
}
if (!args.length) fail('expected a WebAssembly module');
const moduleBytes = fs.readFileSync(args[0]);
if (argv0 !== undefined) args[0] = argv0;
const wasi = new WASI({ version: 'preview1', returnOnExit: true, args, env, preopens });
const m = new WebAssembly.Module(moduleBytes);
process.exitCode = wasi.start(new WebAssembly.Instance(m, wasi.getImportObject()));
