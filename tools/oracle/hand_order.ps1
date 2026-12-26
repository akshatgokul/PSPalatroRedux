# Prints pairs(G.GAME.hands) order as the shipped game sees it: runs the table constructor cut from
# game.lua inside the game's own lua51.dll. The result is HAND_ORDER in rolls.lua, because the
# test LuaJIT randomises that order per process.
# powershell -ExecutionPolicy Bypass -File hand_order.ps1 GAME_LUA GAME_DIR
param([string]$GameLua, [string]$GameDir)
$env:PATH = "$GameDir;$env:PATH"
Add-Type -TypeDefinition @'
using System; using System.Runtime.InteropServices;
public static class L {
  const CallingConvention C = CallingConvention.Cdecl;
  [DllImport("lua51.dll", CallingConvention=C)] public static extern IntPtr luaL_newstate();
  [DllImport("lua51.dll", CallingConvention=C)] public static extern void luaL_openlibs(IntPtr s);
  [DllImport("lua51.dll", CallingConvention=C)] public static extern int luaL_loadstring(IntPtr s, string c);
  [DllImport("lua51.dll", CallingConvention=C)] public static extern int lua_pcall(IntPtr s, int a, int r, int e);
  [DllImport("lua51.dll", CallingConvention=C)] public static extern IntPtr lua_tolstring(IntPtr s, int i, IntPtr n);
  public static string Run(string c) {
    IntPtr s = luaL_newstate(); luaL_openlibs(s);
    int bad = luaL_loadstring(s, c); if (bad == 0) bad = lua_pcall(s, 0, 1, 0);
    string o = Marshal.PtrToStringAnsi(lua_tolstring(s, -1, IntPtr.Zero));
    if (bad != 0) throw new Exception(o); return o;
  }
}
'@
$src = [IO.File]::ReadAllText($GameLua)
$m = [regex]::Match($src, '(?s)\n\s+hands = (\{.*?\n        \})')
if (-not $m.Success) { throw 'hands table not found' }
[L]::Run('local h = ' + $m.Groups[1].Value + ' local o = {} for k in pairs(h) do o[#o+1] = k end return jit.version.." "..table.concat(o, ",")')
