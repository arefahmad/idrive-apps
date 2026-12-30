// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Robert Nisipeanu
/* This repository's waze-on-cluster release tags, for the tests that run
 * earlier releases' code: the ones at hand, and those fetched from origin
 * when missing. A shallow checkout (CI) fetches them shallow; a full clone
 * stays full.
 *
 * A fork has its own releases only, not the upstream ones made before it (or
 * merged since): those origin lacks come from UPSTREAM, up to this checkout's
 * version. A tag at hand is never replaced: a fork's release may carry the
 * version of an upstream one with other contents.
 *
 * Test processes running side by side in one checkout fetch at the same
 * time, and git lets one write at a time (the shallow file, a tag's ref): a
 * fetch that fails on a lock another git holds is tried again, until it
 * succeeds or another error, or none for FETCH_MS. Any other failure (no
 * origin, no network) ends it at once.
 *
 *   var tags = require('./release_tags.js');
 *   tags.list()          ['waze-on-cluster@0.5.0', ...], or null outside a git checkout
 *   tags.has(tag)        whether the tag is at hand
 *   tags.fetch(pattern)  fetches refs/tags/<pattern> ('waze-on-cluster@0.10.12',
 *                        'waze-on-cluster@*') from origin, then what it lacks from
 *                        UPSTREAM; '' when it worked, else git's words
 */
'use strict';

var fs = require('fs');
var path = require('path');
var cp = require('child_process');

var REPO = path.join(__dirname, '..', '..', '..', '..');
var UPSTREAM = 'https://github.com/robertnisipeanu/idrive-apps';
var FETCH_MS = 120000;
var LOCKED = /\.lock'?:? File exists|Unable to create '[^']*\.lock'|cannot lock ref|shallow file has changed|could not lock|is at [0-9a-f]+ but expected/i;

function git(args) { return cp.execFileSync('git', args, { cwd: REPO, encoding: 'utf8', stdio: ['ignore', 'pipe', 'pipe'], maxBuffer: 1 << 26 }); }

function list() {
    try { return git(['tag', '-l', 'waze-on-cluster@*']).split('\n').filter(Boolean); } catch (e) { return null; }
}

function has(tag) { var l = list(); return !!l && l.indexOf(tag) >= 0; }

/* Blocks this process for ms: the test scripts are synchronous here. */
function pause(ms) { Atomics.wait(new Int32Array(new SharedArrayBuffer(4)), 0, 0, ms); }

/* git args, tried again while another git holds a lock. '' when it worked, else git's words. */
function locked(args) {
    var end = Date.now() + FETCH_MS, wait = 50;
    for (;;) {
        var r = cp.spawnSync('git', args, { cwd: REPO, encoding: 'utf8' });
        if (r.status === 0) return '';
        var words = ((r.stderr || '') + (r.error ? r.error.message : '')).trim() || 'git fetch exited ' + r.status;
        if (!LOCKED.test(words) || Date.now() >= end) return words;
        pause(wait);
        wait = Math.min(wait * 2, 1000);
    }
}

function parts(v) { return v.split('.').map(Number); }
function newer(a, b) { var x = parts(a), y = parts(b), i = 0; while (i < 2 && x[i] === y[i]) i++; return x[i] > y[i]; }

/* pattern's releases up to this checkout's version that UPSTREAM has and
 * this repository lacks. */
function missing(pattern) {
    var here = JSON.parse(fs.readFileSync(path.join(__dirname, '..', '..', 'component.json'), 'utf8')).version;
    var have = list() || [];
    return git(['ls-remote', '--tags', '--refs', UPSTREAM, 'refs/tags/' + pattern]).split('\n').map(function (l) {
        return l.split('refs/tags/')[1];
    }).filter(function (t) {
        var v = t && /^waze-on-cluster@(\d+\.\d+\.\d+)$/.exec(t);
        return v && have.indexOf(t) < 0 && !newer(v[1], here);
    });
}

function fetch(pattern) {
    var shallow = false;
    try { shallow = git(['rev-parse', '--is-shallow-repository']).trim() === 'true'; } catch (e) {}
    var base = ['fetch', '--no-tags'].concat(shallow ? ['--depth=1'] : []);
    var why = locked(base.concat(['origin', '+refs/tags/' + pattern + ':refs/tags/' + pattern])), tags;
    try { tags = missing(pattern); } catch (e) { return why || String(e.stderr || e.message).trim(); }
    if (!tags.length) return why;
    /* two processes may bring the same tag: the same commit, so either's is right */
    return locked(base.concat([UPSTREAM], tags.map(function (t) { return 'refs/tags/' + t + ':refs/tags/' + t; })));
}

module.exports = { git: git, list: list, has: has, fetch: fetch, REPO: REPO };
