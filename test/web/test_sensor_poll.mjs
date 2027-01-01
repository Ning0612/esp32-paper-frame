import assert from "node:assert/strict";
import fs from "node:fs";
import vm from "node:vm";

const js = fs.readFileSync("data/web/ui.js", "utf8");
const start = js.indexOf("let sensorRequestPending");
const end = js.indexOf("environmentForm.addEventListener", start);
assert.ok(start > 0 && end > start);
const fields = new Map();
const context = {
  $: (id) => {
    if (!fields.has(id)) fields.set(id, {});
    return fields.get(id);
  },
  labelSensorStatus: (value) => value,
  t: (key) => key,
  stopEnvironmentPoll() {},
  showAuthForm() {},
  setTimeout, clearTimeout, AbortController,
};
vm.runInNewContext(js.slice(start, end), context);
const read = async (response) => {
  context.fetch = async () => response;
  await context.loadSensorReadings();
};
const healthy = {
  ok: true,
  json: async () => ({data: {environment: {
    status: "online", temperature_c: 22.5, humidity_percent: 57.9,
  }}}),
};
for (const failure of [
  {ok: false, status: 500, json: async () => ({})},
  {ok: true, json: async () => ({data: {}})},
  {ok: true, json: async () => { throw new Error("invalid JSON"); }},
]) {
  await read(healthy);
  assert.equal(context.$("#environment-reading-status").textContent, "online");
  assert.equal(context.$("#environment-temperature").textContent, "22.5 °C");
  await read(failure);
  assert.notEqual(context.$("#environment-reading-status").textContent, "online");
  assert.equal(context.$("#environment-temperature").textContent, "—");
  assert.equal(context.$("#environment-humidity").textContent, "—");
}
await read(healthy);
context.fetch = async () => { throw new Error("offline"); };
await context.loadSensorReadings();
assert.equal(context.$("#environment-reading-status").textContent, "environment.status.unavailable");
await read(healthy);
assert.equal(context.$("#environment-reading-status").textContent, "online");
let stopped = false;
context.stopEnvironmentPoll = () => { stopped = true; };
await read({status: 401});
assert.ok(stopped);
console.log("sensor polling recovery: ok");
