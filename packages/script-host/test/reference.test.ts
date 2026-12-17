// The reference against the code. Every function of the API module and of the helper library has a "---"
// comment (which is what docs/scripting/api.md is generated from), every documented function exists, every
// documented function is named in a test, and the generated file is up to date.
import assert from "node:assert/strict";
import { readFileSync, readdirSync } from "node:fs";
import { dirname, join } from "node:path";
import { test } from "node:test";
import { fileURLToPath } from "node:url";
import { generate, libraryModules, luaSource, parseLuaDocs } from "../scripts/docs.ts";
import { printed } from "./helpers.ts";

const HERE = dirname(fileURLToPath(import.meta.url));

/** Names a module exports, read inside the sandbox: functions and constants of the table, and the methods of the objects it makes. */
async function exported(module: string, objects: Record<string, string>): Promise<string[]> {
  const makers = Object.keys(objects)
    .map((prefix) => `do local object = ${objects[prefix]} for name, value in pairs(getmetatable(object).__index) do if type(value) == "function" then names[#names + 1] = "${prefix}:" .. name end end end`)
    .join("\n");
  const out = await printed(`
    local cl = require("cyberlane")
    local m = require("${module}")
    local short = "${module === "cyberlane" ? "cyberlane" : module.slice("cyberlane.".length)}"
    function on_window(view)
      local names = {}
      for name in pairs(m) do names[#names + 1] = short .. "." .. name end
      ${makers}
      table.sort(names)
      for i = 1, #names, 6 do print(table.concat(names, " ", i, math.min(#names, i + 5))) end
    end
  `);
  return out.join(" ").split(" ").filter((n) => n.length > 0);
}

/** How a script makes each of the library's objects. */
const OBJECTS: Record<string, Record<string, string>> = {
  track: { tracker: "m.new(cl.init)" },
  dodge: { dodger: "m.new(cl.init)" },
  lasthit: { forecast: "m.new(cl.init)" },
  orbwalk: { walker: "m.new(cl.init)" },
  combo: { combo: "m.new({})" },
  shop: { planner: "m.new({})" },
};

function testSources(): string {
  let text = "";
  for (const file of readdirSync(HERE)) if (file.endsWith(".test.ts") && file !== "reference.test.ts") text += readFileSync(join(HERE, file), "utf8");
  return text;
}

test("reference: every function of require(\"cyberlane\") is documented, and nothing is documented that is not there", async () => {
  const documented = parseLuaDocs(luaSource("host/api.lua")).entries.map((e) => e.name);
  const actual = await exported("cyberlane", {});
  assert.deepEqual([...documented].sort(), actual);
  assert.ok(actual.length >= 40, `${actual.length} names`);
});

for (const module of libraryModules()) {
  test(`reference: cyberlane.${module} is documented name by name`, async () => {
    const doc = parseLuaDocs(luaSource(`lib/${module}.lua`));
    assert.ok(doc.intro.length > 80, "the module starts with a comment that says what it is for");
    const documented = doc.entries.map((e) => e.name).sort();
    const actual = await exported(`cyberlane.${module}`, OBJECTS[module] ?? {});
    assert.deepEqual(documented, actual);
    for (const e of doc.entries) assert.ok(e.text.length > 15, `${e.name} is described`);
  });
}

test("reference: every documented function of the library is named in a test", () => {
  const tests = testSources();
  const missing: string[] = [];
  for (const module of libraryModules()) {
    for (const e of parseLuaDocs(luaSource(`lib/${module}.lua`)).entries) if (!tests.includes(e.name)) missing.push(e.name);
  }
  assert.deepEqual(missing, [], "library functions that no test mentions");
});

test("reference: every action and read function of the API is used in a test", () => {
  const tests = testSources();
  const missing: string[] = [];
  for (const e of parseLuaDocs(luaSource("host/api.lua")).entries) {
    const short = e.name.replace("cyberlane.", "cl.");
    if (!tests.includes(short + "(") && !tests.includes(short) && !tests.includes(e.name)) missing.push(e.name);
  }
  assert.deepEqual(missing, []);
});

test("reference: docs/scripting/api.md is what the generator writes", () => {
  const current = readFileSync(join(HERE, "..", "..", "..", "docs", "scripting", "api.md"), "utf8");
  assert.equal(current, generate(), "run: node packages/script-host/scripts/docs.ts");
});

test("reference: the sandbox table in the reference names what the sandbox has", async () => {
  const text = generate();
  const section = text.slice(text.indexOf("## 3. The sandbox"), text.indexOf("Left out, and why"));
  const out = await printed(`
    local names = {}
    for k, v in pairs(_G) do if type(v) ~= "table" then names[#names + 1] = k end end
    for _, lib in ipairs({ "string", "table" }) do for k in pairs(_G[lib]) do names[#names + 1] = k end end
    table.sort(names)
    for i = 1, #names, 8 do print(table.concat(names, " ", i, math.min(#names, i + 7))) end
  `);
  for (const name of out.join(" ").split(" ")) assert.ok(section.includes("`" + name), `the reference lists ${name}`);
});
