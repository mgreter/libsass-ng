'use strict';

const { spawnSync } = require('node:child_process');
const { createHash } = require('node:crypto');
const path = require('node:path');

const root = __dirname;
const usage = `Usage: npm run bench -- [--compiler dart|sassc] [--sassc PATH] [--warmup N] [--runs N] [--json]

Defaults: --compiler dart --warmup 1 --runs 3
For SassC, pass the path to the executable with --sassc.`;

function parseArgs(args) {
  const options = { compiler: 'dart', warmup: 1, runs: 3, json: false };
  const seen = new Set();
  for (let i = 0; i < args.length; i++) {
    const arg = args[i];
    if (arg === '--help') {
      console.log(usage);
      process.exit(0);
    }
    if (seen.has(arg)) throw new Error(`Duplicate option: ${arg}`);
    seen.add(arg);
    if (arg === '--json') {
      options.json = true;
    } else if (['--compiler', '--sassc', '--warmup', '--runs'].includes(arg)) {
      const value = args[++i];
      if (!value || value.startsWith('--')) throw new Error(`Missing value for ${arg}`);
      if (arg === '--compiler') options.compiler = value;
      if (arg === '--sassc') options.sassc = path.resolve(value);
      if (arg === '--warmup' || arg === '--runs') {
        if (!/^(0|[1-9]\d*)$/.test(value) || Number(value) > 100) {
          throw new Error(`${arg} must be an integer between 0 and 100`);
        }
        options[arg.slice(2)] = Number(value);
      }
    } else {
      throw new Error(`Unknown option: ${arg}`);
    }
  }
  if (!['dart', 'sassc'].includes(options.compiler)) throw new Error('Compiler must be dart or sassc');
  if (options.runs < 1) throw new Error('--runs must be at least 1');
  if (options.compiler === 'sassc' && !options.sassc) throw new Error('--sassc is required for SassC');
  if (options.compiler === 'dart' && options.sassc) throw new Error('--sassc requires --compiler sassc');
  return options;
}

function execute(command, args) {
  const start = process.hrtime.bigint();
  const result = spawnSync(command, args, { cwd: root, maxBuffer: 128 * 1024 * 1024 });
  const elapsedMs = Number(process.hrtime.bigint() - start) / 1e6;
  if (result.error) throw new Error(`Could not run ${command}: ${result.error.message}`);
  if (result.status !== 0) {
    throw new Error(`${command} failed (exit ${result.status}, signal ${result.signal || 'none'}):\n${result.stderr.toString()}`);
  }
  return { output: result.stdout, elapsedMs };
}

function main() {
  const options = parseArgs(process.argv.slice(2));
  const command = options.compiler === 'dart' ? process.execPath : options.sassc;
  const prefix = options.compiler === 'dart' ? [path.join(root, 'node_modules', 'sass', 'sass.js')] : [];
  const version = execute(command, [...prefix, '--version']).output.toString().trim();
  const args = [...prefix, '--quiet', '--style=expanded',
    `--load-path=${path.join(root, 'node_modules')}`,
    `--load-path=${path.join(root, 'node_modules', '@uswds', 'uswds', 'packages')}`];
  if (options.compiler === 'dart') args.push('--no-source-map');
  args.push(path.join(root, 'frameworks.scss'));

  const markers = {
    govuk: '.govuk-body', bulma: '.columns', carbon: '.cds--', foundation: '.drilldown',
    bootstrap: '.accordion-button', uswds: '.usa-button', uikit: '.uk-button',
    vuetify: '.v-btn', material: '.mdc-button'
  };
  const samples = [];
  let digest;
  let bytes;
  for (let i = 0; i < options.warmup + options.runs; i++) {
    const result = execute(command, args);
    const css = result.output;
    for (const [framework, marker] of Object.entries(markers)) {
      if (!css.includes(Buffer.from(marker))) throw new Error(`Missing ${framework} output marker: ${marker}`);
    }
    const hash = createHash('sha256').update(css).digest('hex');
    if (digest && hash !== digest) throw new Error('Output changed between iterations');
    digest = hash;
    bytes = css.length;
    if (i >= options.warmup) samples.push(result.elapsedMs);
  }
  const sorted = [...samples].sort((a, b) => a - b);
  const mid = Math.floor(sorted.length / 2);
  const medianMs = sorted.length % 2 ? sorted[mid] : (sorted[mid - 1] + sorted[mid]) / 2;
  const report = { compiler: options.compiler, version, warmup: options.warmup, runs: options.runs,
    samplesMs: samples, medianMs, outputBytes: bytes, sha256: digest };
  if (options.json) {
    console.log(JSON.stringify(report, null, 2));
  } else {
    console.log(`${report.compiler}: ${report.version}`);
    console.log(`Warmups: ${report.warmup}; measured runs: ${report.runs}`);
    console.log(`Samples (ms): ${samples.map(ms => ms.toFixed(2)).join(', ')}`);
    console.log(`Median: ${medianMs.toFixed(2)} ms`);
    console.log(`Output: ${bytes} bytes; SHA-256: ${digest}`);
  }
}

try {
  main();
} catch (error) {
  console.error(`Benchmark failed: ${error.message}`);
  process.exitCode = 1;
}
