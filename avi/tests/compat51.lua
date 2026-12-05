-- LuaJIT -> PUC Lua 5.1 compatibility layer for the xp154 SASL code (AVI, 01/12).
-- Offered to HOST (contract/requests_HOST.md H6..H8); the offline harness loads every module through compat51.load().
--   * string escapes \xHH and \z (LuaJIT/5.2) rewritten to 5.1 (\ddd / removed) at load time - 5.1 would silently give "xHH"
--   * xpcall(f, h, ...) passes the extra arguments (LuaJIT semantics)
--   * table.pack, table.unpack, rawlen, string.rep(s, n, sep)
--   * goto is NOT handled here: use the goto51.js patched copies (or rewrite at load time in HOST)
local M = {}

-- rewrite one quoted string body (without quotes)
local function fix_body(b)
	if not b:find("\\", 1, true) then return b end
	local out, i, n = {}, 1, #b
	while i <= n do
		local c = b:sub(i, i)
		if c == "\\" then
			local d = b:sub(i + 1, i + 1)
			if d == "x" and b:sub(i + 2, i + 3):match("^%x%x$") then
				out[#out + 1] = string.format("\\%03d", tonumber(b:sub(i + 2, i + 3), 16)); i = i + 4
			elseif d == "z" then
				local j = i + 2
				while j <= n and b:sub(j, j):match("%s") do j = j + 1 end
				i = j
			elseif d == "u" and b:sub(i + 2, i + 2) == "{" then
				local hex, e = b:match("^(%x+)}()", i + 3)
				local cp = tonumber(hex, 16)
				local s
				if cp < 0x80 then s = string.char(cp)
				elseif cp < 0x800 then s = string.char(0xC0 + math.floor(cp / 64), 0x80 + cp % 64)
				else s = string.char(0xE0 + math.floor(cp / 4096), 0x80 + math.floor(cp / 64) % 64, 0x80 + cp % 64) end
				for k = 1, #s do out[#out + 1] = string.format("\\%03d", s:byte(k)) end
				i = e
			else
				out[#out + 1] = c .. d; i = i + 2
			end
		else
			out[#out + 1] = c; i = i + 1
		end
	end
	return table.concat(out)
end

-- scan the source: skip comments and long strings, rewrite quoted strings
function M.fix_source(src)
	if not (src:find("\\x", 1, true) or src:find("\\z", 1, true) or src:find("\\u{", 1, true)) then return src, 0 end
	local out, i, n, nfix = {}, 1, #src, 0
	local last = 1
	while i <= n do
		local c = src:sub(i, i)
		if c == "-" and src:sub(i + 1, i + 1) == "-" then
			local eq = src:match("^%[(=*)%[", i + 2)
			if eq then
				local _, e = src:find("]" .. eq .. "]", i + 4 + #eq, true); i = (e or n) + 1
			else
				local e = src:find("\n", i, true); i = (e or n) + 1
			end
		elseif c == "[" and src:match("^%[=*%[", i) then
			local eq = src:match("^%[(=*)%[", i)
			local _, e = src:find("]" .. eq .. "]", i + 2 + #eq, true); i = (e or n) + 1
		elseif c == '"' or c == "'" then
			local j = i + 1
			while j <= n do
				local d = src:sub(j, j)
				if d == "\\" then j = j + 2
				elseif d == c or d == "\n" then break
				else j = j + 1 end
			end
			local body = src:sub(i + 1, j - 1)
			local fb = fix_body(body)
			if fb ~= body then
				out[#out + 1] = src:sub(last, i); out[#out + 1] = fb; last = j; nfix = nfix + 1
			end
			i = j + 1
		else
			i = i + 1
		end
	end
	out[#out + 1] = src:sub(last)
	return table.concat(out), nfix
end

M.fixed_files = {}
-- port-side source patches (avi/patches/port_patches.lua, HOST V.PATCHES format): exact-match, line preserving
M.patched = {}
local PP
local function apply_patches(src, path)
	if PP == nil then local f = io.open("%USERPROFILE%/Documents/Tu154M_MSFS/avi/patches/port_patches.lua", "rb"); PP = f and loadstring(f:read("*a"))() or false; if f then f:close() end end
	if not PP then return src end
	local p = path:gsub("\\", "/")
	for suf, list in pairs(PP) do
		if p:sub(-#suf) == suf then
			local lines = {}
			for line in (src .. "\n"):gmatch("([^\n]*)\n") do lines[#lines + 1] = line end
			for _, e in ipairs(list) do
				local l = lines[e[1]]; local t = l and l:match("^%s*(.-)%s*\r?$")
				if t ~= e[2] then io.stderr:write("PATCH MISMATCH " .. p .. ":" .. e[1] .. "\n"); return src end
			end
			for _, e in ipairs(list) do local l = lines[e[1]]; lines[e[1]] = l:match("^(%s*)") .. e[3] .. (l:match("\r$") or "") end
			M.patched[suf] = true
			if src:sub(-1) ~= "\n" and lines[#lines] == "" then lines[#lines] = nil end
			return table.concat(lines, "\n")
		end
	end
	return src
end
function M.loadfile(path)
	local f, err = io.open(path, "rb")
	if not f then return nil, err end
	local src = f:read("*a"); f:close()
	if src:sub(1, 3) == "\239\187\191" then src = src:sub(4) end
	src = apply_patches(src, path)
	local fixed, nfix = M.fix_source(src)
	if nfix > 0 then M.fixed_files[path] = nfix end
	return loadstring(fixed, "@" .. path)
end

function M.install()
	if M.installed then return end
	M.installed = true
	local _xpcall = xpcall
	xpcall = function(f, h, ...)
		local n = select("#", ...)
		if n == 0 then return _xpcall(f, h) end
		local a = { ... }
		return _xpcall(function() return f(unpack(a, 1, n)) end, h)
	end
	table.pack = table.pack or function(...) return { n = select("#", ...), ... } end
	table.unpack = table.unpack or unpack
	rawlen = rawlen or function(t) return #t end
	local _rep = string.rep
	string.rep = function(s, n, sep)
		if not sep or sep == "" or n <= 1 then return _rep(s, n) end
		return _rep(s .. sep, n - 1) .. s
	end
	local _dofile = dofile
	dofile = function(path)
		if not path then return _dofile() end
		local fn, err = M.loadfile(path)
		if not fn then error(err, 2) end
		return fn()
	end
	loadfile = function(path) return M.loadfile(path) end
end

return M
