// SPDX-License-Identifier: MIT
// Tests for the logic of the portal's page, run by Node from the page file itself:
// the script is taken out of lib/pb_portal/web/portal.html as the reader serves it,
// and its first half (PB), which touches no page, is exercised here.
//
//   node --test test/web/
//
// The exchange format's example files (test/fixtures/exchange/) are judged here by
// the page's code and, in test/tools/test_pbexchange.py, by the reference tool:
// both must reach the verdicts of expected.json.
'use strict';
const assert = require('node:assert/strict');
const crypto = require('node:crypto');
const fs = require('node:fs');
const path = require('node:path');
const test = require('node:test');
const zlib = require('node:zlib');

const ROOT = path.resolve(__dirname, '..', '..');
const PAGE = fs.readFileSync(path.join(ROOT, 'lib', 'pb_portal', 'web', 'portal.html'), 'utf8');
const FIXTURES = path.join(ROOT, 'test', 'fixtures', 'exchange');
const between = (open, close) => {
  const start = PAGE.indexOf(open);
  const end = PAGE.indexOf(close, start);
  assert.ok(start >= 0 && end > start, 'the page has ' + open);
  return PAGE.slice(start + open.length, end);
};
const SCRIPT = between('<script>', '</script>');
const STYLE = between('<style>', '</style>');
// No document here, so only PB is built; the page part of the script does not run.
const PB = new Function(SCRIPT + '\nreturn PB;')();
const bytes = (name) => new Uint8Array(fs.readFileSync(path.join(FIXTURES, name)));
const plain = (report) => {
  const copy = JSON.parse(JSON.stringify(report));
  delete copy.message;
  for (const note of copy.notes || []) delete note.message;
  return copy;
};
const STAMP = '2026-12-17T09:05:00-05:00';

test('the page is one file the reader can serve under its policy', () => {
  assert.equal(PAGE.split('<script>').length, 2, 'exactly one script element, without attributes');
  assert.equal(PAGE.split('<style>').length, 2, 'exactly one style element, without attributes');
  assert.equal((PAGE.match(/<script[\s>]/g) || []).length, 1);
  assert.equal((PAGE.match(/<style[\s>]/g) || []).length, 1);
  const markup = PAGE.replace(SCRIPT, '').replace(STYLE, '');
  assert.doesNotMatch(markup, /\sstyle\s*=/i, 'no style attribute: the policy would drop it');
  assert.doesNotMatch(markup, /\son[a-z]+\s*=/i, 'no event attribute: the policy would drop it');
  assert.doesNotMatch(markup, /<(link|iframe|object|embed|img|audio|video|base|form)\b/i, 'nothing that loads or posts');
  // Nothing is fetched from elsewhere: the only addresses are XML name spaces.
  const addresses = (PAGE.match(/https?:\/\/[^\s"'<>)]+/g) || []).filter((url) => !url.startsWith('http://www.w3.org/'));
  assert.deepEqual(addresses, []);
  for (const banned of ['eval(', 'new Function', 'innerHTML', 'outerHTML', 'insertAdjacentHTML', 'document.write', 'setAttribute(\'style\'', 'cssText', 'localStorage.setItem(\'pb.s', 'sessionStorage']) {
    assert.ok(!SCRIPT.includes(banned), 'the script does not use ' + banned);
  }
  assert.match(SCRIPT, /credentials: 'same-origin'/);
});

test('SHA-256 is the one everybody else computes', () => {
  const cases = [new Uint8Array(0), Buffer.from('abc'), Buffer.alloc(55, 0x61), Buffer.alloc(56, 0x61), Buffer.alloc(63, 1), Buffer.alloc(64, 2), Buffer.alloc(65, 3), Buffer.alloc(119), Buffer.alloc(120), crypto.randomBytes(1000), crypto.randomBytes(262144)];
  for (const data of cases) {
    assert.equal(PB.sha256(data), crypto.createHash('sha256').update(data).digest('hex'), 'length ' + data.length);
  }
  assert.equal(PB.sha256(PB.utf8('# Plan\nShip the portal.\n')), '191168be' + PB.sha256(PB.utf8('# Plan\nShip the portal.\n')).slice(8));
});

test('CRC-32 is the ZIP one', () => {
  assert.equal(PB.crc32(Buffer.from('123456789')), 0xcbf43926);
  assert.equal(PB.crc32(new Uint8Array(0)), 0);
  const data = crypto.randomBytes(5000);
  let reference = 0xffffffff;
  for (const byte of data) {
    reference ^= byte;
    for (let k = 0; k < 8; k++) reference = reference & 1 ? 0xedb88320 ^ (reference >>> 1) : reference >>> 1;
  }
  assert.equal(PB.crc32(data), (reference ^ 0xffffffff) >>> 0);
});

test('inflate gives back what any deflate packed', () => {
  const samples = [
    Buffer.alloc(0),
    Buffer.from('a'),
    Buffer.from('hello hello hello hello hello\n'),
    Buffer.from('The same line, again and again.\n'.repeat(500)),
    crypto.randomBytes(70000),  // does not compress: stored blocks
    Buffer.from(Array.from({length: 200000}, (_, i) => 'abcdefghijklmnopqrstuvwxyz \n'.charCodeAt((i * 7 + (i >> 5)) % 28))),
    Buffer.from(fs.readFileSync(path.join(ROOT, 'lib', 'pb_portal', 'web', 'portal.html'))).subarray(0, 60000),
  ];
  for (const sample of samples) {
    for (const level of [0, 1, 6, 9]) {
      for (const strategy of [zlib.constants.Z_DEFAULT_STRATEGY, zlib.constants.Z_FIXED, zlib.constants.Z_HUFFMAN_ONLY]) {
        const packed = zlib.deflateRawSync(sample, {level, strategy});
        const result = PB.inflate(packed, 262144);
        assert.equal(result.status, 'ok', `length ${sample.length} level ${level} strategy ${strategy}`);
        assert.equal(result.used, packed.length);
        assert.ok(Buffer.from(result.data).equals(sample));
      }
    }
  }
});

test('inflate stops at its ceiling and refuses what is damaged', () => {
  const bomb = zlib.deflateRawSync(Buffer.alloc(32 * 1024 * 1024), {level: 9});
  assert.ok(bomb.length < 40000);
  assert.equal(PB.inflate(bomb, 262144).status, 'too_large');
  assert.equal(PB.inflate(zlib.deflateRawSync(Buffer.alloc(1000, 0x61)), 999).status, 'too_large');
  assert.equal(PB.inflate(zlib.deflateRawSync(Buffer.alloc(1000, 0x61)), 1000).status, 'ok');
  const good = zlib.deflateRawSync(Buffer.from('The same line, again and again.\n'.repeat(50)), {level: 9});
  for (let cut = 0; cut < good.length; cut++) assert.equal(PB.inflate(good.subarray(0, cut), 262144).status, 'damaged', 'cut at ' + cut);
  assert.equal(PB.inflate(Buffer.from([0x07]), 100).status, 'damaged');  // block type 3
  assert.equal(PB.inflate(Buffer.from([0x01, 0x05, 0x00, 0x00, 0x00, 1, 2, 3, 4, 5]), 100).status, 'damaged');  // stored: length check
  assert.equal(PB.inflate(Buffer.from([0x03, 0x00]), 100).status, 'ok');  // empty fixed block
  // Random bytes are never read past, never loop, and never give more than the ceiling.
  for (let i = 0; i < 3000; i++) {
    const noise = crypto.randomBytes(1 + (i % 64));
    const result = PB.inflate(noise, 4096);
    assert.ok(['ok', 'damaged', 'too_large'].includes(result.status));
    if (result.status === 'ok') assert.ok(result.data.length <= 4096 && result.used <= noise.length);
  }
});

test('note paths: the table the reader and the reference tool are tested against', () => {
  const table = JSON.parse(fs.readFileSync(path.join(FIXTURES, 'paths.json'), 'utf8')).paths;
  assert.ok(table.length >= 30);
  for (const line of table) assert.equal(PB.pathError(line.path) === '', line.ok, JSON.stringify(line.path));
  assert.equal(PB.fold('Inbox/IDEA.md'), PB.fold('inbox/idea.MD'));
  assert.notEqual(PB.fold('Resources/É.md'), PB.fold('Resources/é.md'));
});

test('every example archive gets the verdicts of expected.json', () => {
  const expected = JSON.parse(fs.readFileSync(path.join(FIXTURES, 'expected.json'), 'utf8'));
  assert.equal(expected.format, PB.FORMAT);
  const names = Object.keys(expected.files);
  assert.ok(names.length >= 20);
  for (const name of names) {
    const {report, contents} = PB.readArchive(bytes(name));
    assert.deepEqual(plain(report), expected.files[name], name);
    const accepted = (report.notes || []).filter((note) => note.verdict === 'ok');
    assert.deepEqual(Array.from(contents.keys()).sort(), accepted.map((note) => note.path).sort(), name);
    for (const note of accepted) {
      assert.equal(crypto.createHash('sha256').update(contents.get(note.path)).digest('hex'), note.sha256, name + ' ' + note.path);
    }
  }
});

test('the page writes the same bytes as the reference tool', () => {
  const {contents} = PB.readArchive(bytes('good-deflated.zip'));
  assert.equal(contents.size, 5);
  const about = {exportedAt: STAMP, generator: 'make_fixtures'};
  assert.ok(Buffer.from(PB.writeArchive(contents, [], about)).equals(Buffer.from(bytes('good-stored.zip'))), 'ZIP archive, byte for byte');
  assert.ok(Buffer.from(PB.writeBundle(contents, [], about)).equals(Buffer.from(bytes('good-bundle.json'))), 'JSON bundle, byte for byte');
});

test('an export says what it is, and is incomplete when something was left out', () => {
  const notes = new Map([['Projects/plan.md', PB.utf8('# Plan\n')], ['Inbox/idea.md', PB.utf8('idea\n')], ['Resources/\u{1F600}.md', PB.utf8('x')], ['Resources/\uFFFD.md', PB.utf8('y')]]);
  const about = {exportedAt: STAMP, device: {name: 'Pocket Brain', firmware: '0.0.0-test'}, scope: 'all'};
  const whole = PB.buildManifest(notes, [], about);
  assert.deepEqual(Object.keys(whole), ['format', 'exported_at', 'generator', 'device', 'scope', 'complete', 'notes', 'skipped']);
  assert.equal(whole.generator, 'pocket-brain-portal');
  assert.equal(whole.complete, true);
  // Code point order, as Python sorts: U+FFFD before U+1F600 (UTF-16 order would say the opposite).
  assert.deepEqual(whole.notes.map((note) => note.path), ['Inbox/idea.md', 'Projects/plan.md', 'Resources/\uFFFD.md', 'Resources/\u{1F600}.md']);
  assert.equal(PB.buildManifest(notes, [{path: 'Resources/huge.md', reason: 'too_large'}], about).complete, false);
  assert.equal(PB.buildManifest(notes, [], {exportedAt: STAMP, partial: true}).complete, false);
  for (const data of [PB.writeArchive(notes, [], about), PB.writeBundle(notes, [], about)]) {
    const {report, contents} = PB.readArchive(data);
    assert.equal(report.archive, 'ok');
    assert.ok(report.manifest && report.complete);
    assert.ok(report.notes.every((note) => note.verdict === 'ok'));
    assert.equal(contents.size, 4);
    for (const [name, content] of notes) assert.ok(Buffer.from(contents.get(name)).equals(Buffer.from(content)));
  }
  assert.equal(PB.readArchive(PB.writeArchive(new Map(), [], about)).report.notes.length, 0);
});

test('bytes travel unchanged: a BOM, CRLF line ends and every plane of Unicode', () => {
  const tricky = Buffer.concat([Buffer.from([0xef, 0xbb, 0xbf]), Buffer.from('# Title\r\nline\r\n\u00e9\u4e2d\u{1F600}\u2028\ttab "quote" \\ back\n\n')]);
  const notes = new Map([['Inbox/tricky.md', new Uint8Array(tricky)]]);
  for (const data of [PB.writeArchive(notes, [], {exportedAt: STAMP}), PB.writeBundle(notes, [], {exportedAt: STAMP})]) {
    const {report, contents} = PB.readArchive(data);
    assert.equal(report.notes[0].verdict, 'ok');
    assert.ok(Buffer.from(contents.get('Inbox/tricky.md')).equals(tricky));
  }
  assert.equal(PB.text(new Uint8Array([0xc3, 0x28])), null);
  assert.equal(PB.text(new Uint8Array([0xed, 0xa0, 0x80])), null);  // a surrogate is not UTF-8
  const lone = PB.utf8(JSON.stringify({format: PB.FORMAT, complete: true, notes: [{path: 'Inbox/a.md', size: 3, sha256: 'x', content: 'PLACE'}]}).replace('PLACE', '\\ud800'));
  assert.equal(PB.readArchive(lone).report.notes[0].verdict, 'not_text');
});

test('a file is an archive only when it is one', () => {
  assert.equal(PB.isArchive('export.zip', bytes('good-stored.zip')), true);
  assert.equal(PB.isArchive('whatever.md', bytes('good-stored.zip')), true);
  assert.equal(PB.isArchive('bundle.json', bytes('good-bundle.json')), true);
  assert.equal(PB.isArchive('bundle.JSON', bytes('good-bundle.json')), true);
  assert.equal(PB.isArchive('list.json', PB.utf8('{"books": ["one"]}')), false);
  assert.equal(PB.isArchive('list.json', PB.utf8('[1, 2]')), false);
  assert.equal(PB.isArchive('broken.json', PB.utf8('{')), false);
  assert.equal(PB.isArchive('note.md', PB.utf8('{"format": "pocket-brain-export/1"}')), false);
  assert.equal(PB.isArchive('later.json', PB.utf8('{"format": "pocket-brain-export/2"}')), true);  // an archive, then refused as such
  assert.equal(PB.readArchive(PB.utf8('{"format": "pocket-brain-export/2"}')).report.archive, 'bad_manifest');
});

test('loose files are judged like the notes of an archive', () => {
  const {report, contents} = PB.readLoose([
    {path: 'Inbox/a.md', bytes: PB.utf8('a\n')},
    {path: 'Inbox/A.md', bytes: PB.utf8('other\n')},
    {path: 'Inbox/photo.png', bytes: new Uint8Array([1, 2])},
    {path: 'Inbox/latin.md', bytes: new Uint8Array([0xe9])},
    {path: 'Inbox/big.md', bytes: new Uint8Array(262145)},
    {path: 'Inbox/sub/../x.md', bytes: PB.utf8('x')},
  ]);
  assert.deepEqual(report.notes.map((note) => note.verdict), ['ok', 'duplicate_path', 'bad_path', 'not_text', 'too_large', 'bad_path']);
  assert.deepEqual(Array.from(contents.keys()), ['Inbox/a.md']);
  assert.equal(report.manifest, false);
});

test('the import preview: nothing replaces a note unless it was ticked', () => {
  const {report} = PB.readArchive(bytes('good-stored.zip'));
  const checks = new Map([
    ['Projects/plan.md', {ok: true, kind: 'markdown', warnings: [], exists: true, same: false, current_revision: 'r1'}],
    ['Inbox/idea.md', {ok: true, kind: 'markdown', warnings: ['no front matter'], exists: false, same: false, current_revision: null}],
    ['Resources/café.md', {ok: true, kind: 'markdown', warnings: [], exists: true, same: true, current_revision: 'r3'}],
    ['Resources/list.json', {ok: false, code: 'bad_json', message: 'not JSON'}],
    ['Areas/Habits/2026-12/2026-12-16-day.md', {ok: true, kind: 'habit-day', warnings: [], exists: false, same: false, current_revision: null}],
  ]);
  const rows = PB.planRows(report, checks);
  const state = Object.fromEntries(rows.map((row) => [row.path, row.state]));
  assert.deepEqual(state, {'Areas/Habits/2026-12/2026-12-16-day.md': 'new', 'Inbox/idea.md': 'new', 'Projects/plan.md': 'differs', 'Resources/café.md': 'same', 'Resources/list.json': 'refused'});
  assert.deepEqual(PB.countRows(rows), {new: 2, same: 1, differs: 1, refused: 1, unchecked: 0, habit: 1});
  const ticks = PB.defaultTicks(rows);
  // By default: the new notes, never a replacement, and no Pocket Habit note.
  assert.deepEqual(PB.planWrites(rows, ticks, false).map((row) => [row.path, row.base]), [['Inbox/idea.md', null]]);
  assert.deepEqual(PB.planWrites(rows, ticks, true).map((row) => row.path), ['Areas/Habits/2026-12/2026-12-16-day.md', 'Inbox/idea.md']);
  ticks.add('Projects/plan.md');
  ticks.add('Resources/café.md');   // same: nothing to write, ticked or not
  ticks.add('Resources/list.json');  // refused: never written
  assert.deepEqual(PB.planWrites(rows, ticks, false).map((row) => [row.path, row.base]), [['Inbox/idea.md', null], ['Projects/plan.md', 'r1']]);
  // A refused note of the archive never reaches the reader, whatever it answers.
  const bad = PB.readArchive(bytes('bad-hash.zip')).report;
  const all = new Map(bad.notes.map((note) => [note.path, {ok: true, exists: false, same: false}]));
  const badRows = PB.planRows(bad, all);
  assert.equal(badRows.find((row) => row.path === 'Projects/plan.md').state, 'refused');
  assert.deepEqual(PB.planWrites(badRows, new Set(bad.notes.map((note) => note.path)), true).map((row) => row.path), ['Inbox/idea.md']);
  // A note the reader was not asked about yet is not written either.
  assert.equal(PB.planRows(report, new Map())[0].state, 'unchecked');
  assert.equal(PB.planWrites(PB.planRows(report, new Map()), new Set(report.notes.map((note) => note.path)), true).length, 0);
});

test('the editor keeps a note\'s line ends, and knows when nothing changed', () => {
  assert.equal(PB.fromEditor('a\nb\n', 'a\r\nold\r\n'), 'a\r\nb\r\n');
  assert.equal(PB.fromEditor('a\nb\n', 'a\nold\n'), 'a\nb\n');
  assert.equal(PB.fromEditor('a\r\nb\r', 'x\n'), 'a\nb\n');
  assert.equal(PB.sameText('a\nb\n', 'a\r\nb\r\n'), true);
  assert.equal(PB.sameText('a\nb', 'a\r\nb\r\n'), false);
  assert.equal(PB.copyPath('Projects/plan.md', '0905'), 'Projects/plan-copy-0905.md');
  const long = PB.copyPath('Inbox/' + 'é'.repeat(30) + '.md', '0905');
  assert.equal(PB.pathError(long), '');
  assert.ok(long.endsWith('-copy-0905.md'));
  const notes = [{path: 'Projects/Plan.md'}, {path: 'Projects/garden/plan b.md'}, {path: 'Inbox/idea.md'}];
  assert.deepEqual(PB.filterNotes(notes, 'PLAN', '').map((note) => note.path), ['Projects/Plan.md', 'Projects/garden/plan b.md']);
  assert.deepEqual(PB.filterNotes(notes, 'plan garden', '').length, 1);
  assert.deepEqual(PB.filterNotes(notes, '', 'Inbox').length, 1);
});

test('sign-in code, clock and file names', () => {
  assert.equal(PB.formatCode('k7qf2mxa'), 'K7QF-2MXA');
  assert.equal(PB.formatCode(' k7qf - 2mxa99 '), 'K7QF-2MXA');
  assert.equal(PB.formatCode('k7'), 'K7');
  assert.equal(PB.codeFromHash('#code=K7QF-2MXA'), 'K7QF-2MXA');
  assert.equal(PB.codeFromHash('#code=k7qf2mxa'), 'K7QF-2MXA');
  assert.equal(PB.codeFromHash('#code=<b>'), '');
  assert.equal(PB.codeFromHash(''), '');
  const moment = new Date(2026, 11, 17, 9, 5, 30);
  assert.match(PB.localStamp(moment), /^2026-12-17T09:05:30[+-]\d\d:\d\d$/);
  assert.equal(PB.clockDrift('2026-12-17T09:05', moment), 0);
  assert.equal(PB.clockDrift('2026-12-17T10:07', moment), 62);
  assert.equal(PB.clockDrift('2026-12-16T09:05', moment), -1440);
  assert.equal(PB.clockDrift(undefined, moment), null);
  assert.equal(PB.exportName('export', STAMP, 'zip'), 'pocket-brain-export-20261217-0905.zip');
  assert.equal(PB.addDays('2026-12-17', -17), '2026-11-30');
  assert.equal(PB.addDays('2028-02-28', 2), '2028-03-01');
  assert.equal(PB.sizeText(999), '999 B');
  assert.equal(PB.sizeText(2048), '2.0 KB');
  assert.equal(PB.sizeText(65536), '64 KB');
});

const SUMMARY = {
  from: '2026-12-15', to: '2026-12-17',
  habits: [{key: 'deepwork', label: 'Deep work', unit: 'minutes', kind: 'good'}, {key: 'alcohol', label: 'Alcohol', unit: 'count', kind: 'bad'}, {key: 'family', label: '=Family', unit: 'yes/no', kind: 'good'}],
  gauges: ['recovery', 'energy'],
  days: [
    {date: '2026-12-15', checkins: 0, habits: {}, sessions: {}},
    {date: '2026-12-16', checkins: 1, energy: 7.5, recovery: 6, readiness: 62, sleep_hours: 7, pain_place: 'back', pain: 3, priority: 'deepwork', priority_kept: 1, day_rating: 6,
      habits: {deepwork: 110, alcohol: 0}, sessions: {deepwork: {count: 2, satisfying: 1}}},
    {date: '2026-12-17', checkins: 0, habits: {family: 1}, sessions: {}},
  ],
};

test('Pocket Habit: series, scale and CSV', () => {
  assert.deepEqual(PB.metrics(SUMMARY).map((metric) => metric[0]), ['readiness', 'sleep_hours', 'day_rating', 'pain', 'gauge:recovery', 'gauge:energy', 'habit:deepwork', 'habit:alcohol', 'habit:family']);
  // A day with nothing noted has no value: it is not drawn as a zero.
  assert.deepEqual(PB.series(SUMMARY, 'habit:alcohol').map((point) => point.value), [null, 0, null]);
  assert.deepEqual(PB.series(SUMMARY, 'gauge:energy').map((point) => point.value), [null, 7.5, null]);
  assert.deepEqual(PB.series(SUMMARY, 'readiness').map((point) => point.value), [null, 62, null]);
  assert.deepEqual([0, 7, 10, 11, 62, 110, 1440].map(PB.niceMax), [10, 10, 10, 20, 100, 200, 2000]);
  assert.deepEqual([PB.scaleTop('readiness', undefined, 62), PB.scaleTop('habit:family', 'yes/no', 1), PB.scaleTop('habit:deepwork', 'minutes', 110), PB.scaleTop('habit:alcohol', 'count', 0),
    PB.scaleTop('gauge:energy', undefined, 7.5), PB.scaleTop('sleep_hours', undefined, 9)], [100, 1, 200, 10, 10, 10]);
  const csv = PB.habitsCsv(SUMMARY);
  assert.deepEqual(csv.split('\r\n'), [
    'date,checkins,readiness,recovery,energy,sleep_hours,pain_place,pain,priority,priority_kept,day_rating,deepwork,alcohol,family,deepwork_sessions,deepwork_satisfying',
    '2026-12-15,0,,,,,,,,,,,,,,',
    '2026-12-16,1,62,6,7.5,7,back,3,deepwork,1,6,110,0,,2,1',
    '2026-12-17,0,,,,,,,,,,,,1,,',
    '',
  ]);
  assert.equal(PB.csvCell('a,b'), '"a,b"');
  assert.equal(PB.csvCell('say "hi"'), '"say ""hi"""');
  assert.equal(PB.csvCell('=SUM(A1)'), "'=SUM(A1)");
  assert.equal(PB.csvCell('-1'), "'-1");
  assert.equal(PB.csvCell(-1), '-1');
  assert.equal(PB.csvCell(0), '0');
  assert.equal(PB.csvCell(null), '');
});

test('Pocket Habit: the correction form sends only what a person typed, within range', () => {
  const habits = SUMMARY.habits;
  const form = {values: {deepwork: '110', alcohol: ' 0 ', family: ''}, sleep_hours: '7', pain: '', kept: '2', day: '8', pain_place: 'back', priority: 'deepwork', evening: true};
  assert.deepEqual(PB.dayFields(form, habits), {fields: {values: {deepwork: 110, alcohol: 0}, sleep_hours: 7, kept: 2, day: 8, pain_place: 'back', priority: 'deepwork', evening: true}});
  assert.deepEqual(PB.dayFields({values: {}}, habits), {fields: {values: {}, evening: false}});
  assert.deepEqual(PB.dayFields({values: {alcohol: '100'}}, habits).error, ['value', 'Alcohol']);
  assert.deepEqual(PB.dayFields({values: {deepwork: '1441'}}, habits).error, ['value', 'Deep work']);
  assert.deepEqual(PB.dayFields({values: {family: '2'}}, habits).error, ['value', '=Family']);
  assert.deepEqual(PB.dayFields({values: {deepwork: '-5'}}, habits).error, ['value', 'Deep work']);
  assert.deepEqual(PB.dayFields({values: {deepwork: '1.5'}}, habits).error, ['value', 'Deep work']);
  assert.deepEqual(PB.dayFields({values: {old_habit: '1440'}}, habits).fields.values, {old_habit: 1440});
  assert.deepEqual(PB.dayFields({values: {}, sleep_hours: '4'}, habits).error, ['answer', 'sleep_hours']);
  assert.deepEqual(PB.dayFields({values: {}, pain: '11'}, habits).error, ['answer', 'pain']);
  assert.deepEqual(PB.dayFields({values: {}, day: '0'}, habits).error, ['answer', 'day']);
  const before = {values: {deepwork: 110, alcohol: 7}, sleep_hours: 7, pain_place: null, pain: null, priority: '', kept: null, day: 6, evening: false};
  const after = {values: {deepwork: 110, alcohol: 0, reading: 20}, sleep_hours: 7, day: 8, evening: true};
  assert.deepEqual(PB.dayChanges(before, after), [['habit:alcohol', 7, 0], ['habit:reading', null, 20], ['day', 6, 8], ['evening', false, true]]);
  assert.deepEqual(PB.dayChanges(before, {values: {deepwork: 110, alcohol: 7}, sleep_hours: 7, day: 6, evening: false}), []);
  assert.deepEqual(PB.dayChanges(null, {values: {alcohol: 0}, evening: false}), [['habit:alcohol', null, 0]]);
  assert.deepEqual(PB.dayChanges(before, {values: {alcohol: 7}, evening: false}), [['habit:deepwork', 110, null], ['sleep_hours', 7, null], ['day', 6, null]]);
});

test('texts: both languages say the same things, and every text the page asks for exists', () => {
  const en = Object.keys(PB.STR.en).sort();
  const fr = Object.keys(PB.STR.fr).sort();
  assert.deepEqual(fr, en, 'the same keys in English and in French');
  assert.ok(en.length > 150);
  for (const lang of ['en', 'fr']) {
    for (const [key, value] of Object.entries(PB.STR[lang])) {
      assert.ok(typeof value === 'string' && value.trim() !== '', lang + ' ' + key);
      const holes = (text) => (text.match(/\{\w+\}/g) || []).sort().join();
      assert.equal(holes(value), holes(PB.STR.en[key]), 'the same {names} in ' + lang + ' ' + key);
    }
  }
  // Every key is written whole in the page ('notes.new'), or built from a family
  // and a code ('v.' + verdict); the families are checked further down.
  const page = SCRIPT.slice(SCRIPT.indexOf('// ---- the page'));
  assert.ok(page.length > 1000);
  const asked = new Set();
  for (const match of page.matchAll(/'([a-z][A-Za-z]*\.[A-Za-z0-9_.\/-]*[A-Za-z0-9_])'/g)) asked.add(match[1]);
  asked.delete('pb.lang');  // the name under which the language choice is kept
  assert.ok(asked.size > 150, 'found ' + asked.size);
  for (const key of asked) assert.ok(PB.has('en', key), 'missing text: ' + key);
  // And no text is left that the page never shows.
  const families = ['v.', 'path.', 'err.', 'kind.', 'f.', 'place.', 'pk.', 'tab.', 'state.', 'unit.', 'hist.', 'export.skip.'];
  for (const key of en) {
    assert.ok(asked.has(key) || families.some((family) => key.startsWith(family) && page.includes("'" + family + "'")), 'a text the page never shows: ' + key);
  }
  // Texts built from a code the reader or the format gives.
  const expected = JSON.parse(fs.readFileSync(path.join(FIXTURES, 'expected.json'), 'utf8'));
  const verdicts = new Set();
  for (const report of Object.values(expected.files)) {
    verdicts.add(report.archive === 'ok' ? 'ok' : report.archive);
    for (const note of report.notes || []) verdicts.add(note.verdict);
  }
  for (const verdict of verdicts) if (verdict !== 'ok') assert.ok(PB.has('en', 'v.' + verdict), 'missing text: v.' + verdict);
  for (const code of ['bad_path', 'too_large', 'bad_utf8', 'control_character', 'bad_front_matter', 'bad_json', 'bad_habit_path', 'bad_habit_note', 'invalid_note']) assert.ok(PB.has('en', 'v.' + code), 'v.' + code);
  for (const why of ['empty', 'long', 'absolute', 'backslash', 'empty_name', 'dots', 'hidden', 'long_name', 'character', 'ending', 'deep', 'folder', 'type']) assert.ok(PB.has('en', 'path.' + why), 'path.' + why);
  for (const code of ['network', 'unauthorized', 'session_expired', 'wrong_code', 'login_closed', 'code_expired', 'too_many_attempts', 'not_found', 'too_large', 'not_text', 'exists', 'revision_mismatch', 'storage_error', 'internal_error', 'clock_not_set', 'not_supported', 'bad_id', 'invalid_note', 'bad_request', 'bad_path', 'forbidden_origin', 'wrong_host', 'bad_csrf']) {
    assert.ok(PB.has('en', 'err.' + code), 'err.' + code);
  }
  for (const kind of ['markdown', 'json', 'habit-checkin', 'habit-day', 'habit-log', 'habit-config']) assert.ok(PB.has('en', 'kind.' + kind), 'kind.' + kind);
  for (const key of ['recovery', 'energy', 'mood', 'comfort', 'calm', 'motivation', 'readiness', 'sleep_hours', 'day_rating', 'pain', 'pain_place', 'priority', 'kept', 'day', 'evening']) assert.ok(PB.has('en', 'f.' + key), 'f.' + key);
  for (const place of ['none', 'head', 'back', 'neck', 'joints', 'other']) assert.ok(PB.has('en', 'place.' + place), 'place.' + place);
  for (const tab of ['notes', 'habits', 'import', 'export', 'history']) assert.ok(PB.has('en', 'tab.' + tab), 'tab.' + tab);
  for (const state of ['new', 'same', 'differs', 'refused', 'unchecked']) assert.ok(PB.has('en', 'state.' + state), 'state.' + state);
  for (const unit of ['minutes', 'count', 'yes/no']) assert.ok(PB.has('en', 'unit.' + unit), 'unit.' + unit);
  assert.equal(PB.say('en', 'no.such.key'), 'no.such.key');
  assert.equal(PB.say('fr', 'tab.notes'), PB.STR.fr['tab.notes']);
});
