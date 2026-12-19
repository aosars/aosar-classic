// Copyright 2026 AOSAR
// SPDX-License-Identifier: Apache-2.0

// Run the published search worker against local files, without a server.
import assert from "node:assert/strict";
import { readFileSync, readdirSync } from "node:fs";
import { resolve } from "node:path";
import { createContext, runInContext } from "node:vm";

const site = resolve(".build/site");
const workers = resolve(site, "assets/javascripts/workers");
const [script] = readdirSync(workers).filter(name => name.endsWith(".js"));
let receive, reply;
const worker = createContext({
  console,
  addEventListener(type, handler) {
    assert.equal(type, "message");
    receive = handler;
  },
  postMessage(value) { reply = value; },
  importScripts(...names) { names.forEach(load); }
});
worker.self = worker;

function load(name) {
  const path = resolve(workers, name);
  runInContext(readFileSync(path, "utf8"), worker, { filename: path });
}

load(script);
const data = JSON.parse(readFileSync(resolve(site, "search/search_index.json"), "utf8"));
data.options = { suggest: false };
await receive({ data: { type: 0, data } });
assert.equal(reply.type, 1);

for (const query of ["routing", "配置", "CAN 配置"]) {
  reply = null;
  await receive({ data: { type: 2, data: query } });
  assert.equal(reply.type, 3);
  assert.ok(reply.data.items.length, "No search results for " + query);
  console.log(query, reply.data.items.length);
}
