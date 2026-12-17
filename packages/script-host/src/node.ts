// Node only: reads script packages from folders. The host itself never touches files; a browser client hands
// it a package it got from the player.
//
// A package folder holds manifest.json, the main file and the modules the manifest lists. A module whose path
// starts with "common/" and that is not in the package folder is taken from the folder "common" next to the
// package: that is how the example bots share their pilot without copying it. Whatever the files' origin, they
// are part of the package and of its hash once it is locked.
import { existsSync, readFileSync, readdirSync, statSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import type { ScriptManifest, ScriptPackage } from "./package.ts";

/** content/scripts of this repository. */
export const SCRIPTS_DIR = join(dirname(fileURLToPath(import.meta.url)), "..", "..", "..", "content", "scripts");

export function loadPackageDir(dir: string): ScriptPackage {
  const manifestPath = join(dir, "manifest.json");
  if (!existsSync(manifestPath)) throw new Error(`no script package at ${dir}: manifest.json is missing`);
  const manifest = JSON.parse(readFileSync(manifestPath, "utf8")) as ScriptManifest;
  const files: Record<string, string> = {};
  const names = [manifest.main ?? "main.lua", ...(Array.isArray(manifest.modules) ? manifest.modules : [])];
  for (const name of names) {
    if (typeof name !== "string" || name.includes("..") || name.startsWith("/")) continue;
    const own = join(dir, name);
    const shared = join(dir, "..", name);
    if (existsSync(own)) files[name] = readFileSync(own, "utf8");
    else if (name.startsWith("common/") && existsSync(shared)) files[name] = readFileSync(shared, "utf8");
    // A missing file is reported when the package is locked.
  }
  return { manifest, files };
}

/** A package of content/scripts by its folder name. */
export function loadScript(name: string, root: string = SCRIPTS_DIR): ScriptPackage {
  if (!/^[a-z0-9][a-z0-9-]*$/.test(name)) throw new Error(`invalid script name "${name}"`);
  return loadPackageDir(join(root, name));
}

/** Folder names of all packages below `root`. */
export function listScripts(root: string = SCRIPTS_DIR): string[] {
  if (!existsSync(root)) return [];
  return readdirSync(root)
    .filter((name) => statSync(join(root, name)).isDirectory() && existsSync(join(root, name, "manifest.json")))
    .sort();
}
