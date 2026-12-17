/** Read for each fresh runtime so a diagnostic can alternate variants in one process. */
export type HostVariant = "baseline" | "pure" | "native";
export function hostVariant(): HostVariant {
  const value = (globalThis as unknown as {process?: {env?: Record<string, string | undefined>}}).process?.env?.CYBERLANE_LUA_VARIANT ?? "native";
  if (value === "baseline" || value === "pure" || value === "native") return value;
  throw new Error(`unknown CYBERLANE_LUA_VARIANT: ${value}`);
}

export function preludeForVariant(source: string, variant: HostVariant): string {
  if (variant === "baseline") return source
    .replace('collectgarbage("generational", 240, 1000)\n', '')
    .replace('  -- Release host references before allocating the next independent snapshot.\n  H.view, H.index = nil, nil\n', '');
  if (variant === "native") return source
    .replace('local decoder_source, host_call = ...', 'local decoder_source, host_call, decode_native = ...')
    .replace('local decode_view = assert(load(decoder_source, "=host.decoders", "t", {}))(s_unpack, S, any, s_byte)', 'local decode_view = decode_native')
    .replace('view, p = decode_view(packet, p)', 'view, p = decode_view(packet, p, S, EMPTY_MAP)');
  return source;
}
