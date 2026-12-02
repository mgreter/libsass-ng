'use strict';

const assert = require('node:assert/strict');
const { spawnSync } = require('node:child_process');
const path = require('node:path');
const test = require('node:test');

function run(...args) {
  const result = spawnSync(process.execPath, [path.join(__dirname, 'run.js'), ...args], { encoding: 'utf8' });
  if (result.error) throw result.error;
  return result;
}

test('help describes both compiler options', () => {
  const result = run('--help');
  assert.equal(result.status, 0);
  assert.match(result.stdout, /--compiler dart\|sassc/);
  assert.match(result.stdout, /--sassc PATH/);
});

test('rejects invalid and incomplete arguments', () => {
  for (const [args, message] of [
    [['--runs', '0'], /--runs must be at least 1/],
    [['--warmup', '-1'], /--warmup must be an integer/],
    [['--compiler', 'sassc'], /--sassc is required/],
    [['--compiler', 'unknown'], /Compiler must be dart or sassc/],
    [['--runs'], /Missing value for --runs/],
    [['--unknown'], /Unknown option/]
  ]) {
    const result = run(...args);
    assert.equal(result.status, 1, args.join(' '));
    assert.match(result.stderr, message);
  }
});

test('reports a missing compiler executable', () => {
  const result = run('--compiler', 'sassc', '--sassc', path.join(__dirname, 'missing-compiler'));
  assert.equal(result.status, 1);
  assert.match(result.stderr, /Could not run.*missing-compiler/);
});

test('reports compiler failures without reporting a benchmark', () => {
  const result = run('--compiler', 'sassc', '--sassc', process.execPath, '--warmup', '0', '--runs', '1');
  assert.equal(result.status, 1);
  assert.match(result.stderr, /failed \(exit/);
  assert.equal(result.stdout, '');
});
