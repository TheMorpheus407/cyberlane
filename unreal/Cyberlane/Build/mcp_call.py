#!/usr/bin/env python3
"""Calls a tool of the Unreal editor's MCP server (started by `remote.sh mcp start`) from the machine it runs on.

    mcp_call.py describe <toolset>                 the toolset's tools with their input schemas
    mcp_call.py <toolset> <tool> '<json arguments>'  one call; prints the result text
    mcp_call.py - <tool> '<json arguments>'          a top-level tool (list_toolsets)

For looking into a running editor and trying a call before it becomes a script; nothing of the build depends on it.
"""
import json
import sys
import urllib.request

URL = "http://127.0.0.1:8791/mcp"
HEADERS = {"Content-Type": "application/json", "Accept": "application/json,text/event-stream"}


def post(body, session=None):
    headers = dict(HEADERS)
    if session:
        headers["Mcp-Session-Id"] = session
    request = urllib.request.Request(URL, json.dumps(body).encode(), headers)
    with urllib.request.urlopen(request, timeout=300) as response:
        text = response.read().decode()
        return response.headers.get("Mcp-Session-Id"), (json.loads(text) if text.strip() else {})


def main():
    session, _ = post({"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {
        "protocolVersion": "2025-06-18", "capabilities": {}, "clientInfo": {"name": "cyberlane", "version": "0"}}})
    post({"jsonrpc": "2.0", "method": "notifications/initialized"}, session)

    def call(name, arguments):
        _, answer = post({"jsonrpc": "2.0", "id": 2, "method": "tools/call", "params": {"name": name, "arguments": arguments}}, session)
        if "error" in answer:
            return "ERROR " + json.dumps(answer["error"])
        return "\n".join(c.get("text", "") for c in answer["result"].get("content", []))

    if sys.argv[1] == "describe":
        text = call("describe_toolset", {"toolset_name": sys.argv[2]})
        only = sys.argv[3:]
        try:
            tools = json.loads(text)
            tools = tools.get("tools", tools)
            for tool in tools:
                short = tool["name"].split(".")[-1]
                if only and short not in only:
                    continue
                print(short, json.dumps(tool.get("inputSchema", {}))[: 6000 if only else 200])
        except ValueError:
            print(text)
    elif sys.argv[1] == "-":
        print(call(sys.argv[2], json.loads(sys.argv[3]) if len(sys.argv) > 3 else {}))
    else:
        arguments = json.loads(sys.argv[3]) if len(sys.argv) > 3 else {}
        print(call("call_tool", {"toolset_name": sys.argv[1], "tool_name": sys.argv[2], "arguments": arguments}))


if __name__ == "__main__":
    main()
