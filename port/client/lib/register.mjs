// node --import ./port/client/lib/register.mjs port/client/record.ts ...   (see roots.mjs)
import { register } from "node:module";

register("./roots.mjs", import.meta.url);
