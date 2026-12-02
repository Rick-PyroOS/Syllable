-- Key and mode logging, to find out where Esc presses and stray normal-mode
-- commands come from. Writes one line per event to
-- stdpath("state")/keylog/keylog.log (on macOS ~/.local/state/nvim/keylog/keylog.log).
--
--   :KeyLog            on/off (also Space tL); remembered across restarts
--   :KeyLog on|off     set it
--   :KeyLog open       open the log in a new tab
--   :KeyLog mark <txt> add a note ("that was an accident") to the log
--   :KeyLog clear      empty the log
--   :KeyLog path       print where the log is
--
-- What a line looks like:
--   16:42:07.153  n   key   dd                        main.cpp
--   16:42:07.410  n   EDIT  normal-mode change (tick 42) main.cpp
--   16:42:09.002  i>n mode  insert -> normal           main.cpp
--   16:42:09.250  n   ESC   again in normal mode (x2 within 1.5s)
--   16:42:11.800  c   cmd   :w
--
-- Privacy: in Insert and command-line modes plain typed characters are NOT
-- logged, only counted ("typed 37 chars"); special keys (Esc, Ctrl/Cmd keys,
-- arrows, Enter, Tab, BS) are logged. Normal/visual/operator keys are logged in
-- full, since those are the commands we're trying to find. Mouse moves, drags
-- and wheel scrolls are dropped.

local M = {}
local api, uv = vim.api, vim.uv or vim.loop

local dir = vim.fn.stdpath("state") .. "/keylog"
local logfile = dir .. "/keylog.log"
local flagfile = dir .. "/enabled"
local ns = api.nvim_create_namespace("keylog")
local group = api.nvim_create_augroup("keylog", { clear = true })

local enabled = false
local pending = {}       -- lines waiting to be written
local typed_count = 0    -- plain chars typed in insert/cmdline since the last logged line
local normal_seq = {}    -- normal-mode keys collected into one "key" line
local seq_timer, flush_timer
local last_esc_ns, esc_run = 0, 0
local last_nkey_ns = 0   -- when a normal-mode key was last typed
local insert_tick = {}   -- changedtick when Insert mode was left, per buffer

local function stamp()
  local s, us = uv.gettimeofday()
  return os.date("%H:%M:%S", s) .. string.format(".%03d", math.floor(us / 1000))
end

local function where()
  local buf = api.nvim_get_current_buf()
  local name = vim.fn.fnamemodify(api.nvim_buf_get_name(buf), ":t")
  local bt, ft = vim.bo[buf].buftype, vim.bo[buf].filetype
  if name == "" then name = "[no name]" end
  if bt ~= "" or (ft ~= "" and name == "[no name]") then
    name = name .. " (" .. (bt ~= "" and bt or "") .. (ft ~= "" and ":" .. ft or "") .. ")"
  end
  if api.nvim_win_get_config(0).relative ~= "" then name = name .. " [float]" end
  return name
end

local function push(mode, kind, text, loc)
  pending[#pending + 1] = string.format("%s  %-3s %-5s %-28s %s", stamp(), mode, kind, text, loc or "")
end

local function flush_typed(mode)
  if typed_count > 0 then
    push(mode, "typed", typed_count .. " chars")
    typed_count = 0
  end
end

local function flush_seq()
  if #normal_seq > 0 then
    push("n", "key", table.concat(normal_seq), where())
    normal_seq = {}
  end
end

local function write()
  flush_seq()
  if #pending == 0 then return end
  pcall(vim.fn.mkdir, dir, "p")
  pcall(vim.fn.writefile, pending, logfile, "a")
  pending = {}
end

local DROP = {
  ["<MouseMove>"] = true, ["<LeftDrag>"] = true, ["<RightDrag>"] = true, ["<MiddleDrag>"] = true,
  ["<LeftRelease>"] = true, ["<RightRelease>"] = true, ["<MiddleRelease>"] = true,
  ["<ScrollWheelUp>"] = true, ["<ScrollWheelDown>"] = true,
  ["<ScrollWheelLeft>"] = true, ["<ScrollWheelRight>"] = true,
}

local function short_mode(m)
  local c = m:sub(1, 1)
  if m:sub(1, 2) == "no" then return "o" end -- operator pending (after d, c, y...)
  if c == "\22" or c == "V" then return "v" end
  return c
end

local function on_key(_, typed)
  if not enabled or not typed or typed == "" then return end
  local k = vim.fn.keytrans(typed)
  if k == "" or DROP[k] then return end
  local mode = short_mode(api.nvim_get_mode().mode)
  local special = k:sub(1, 1) == "<" and #k > 1

  if k == "<Esc>" then
    flush_typed(mode)
    if mode == "n" then
      flush_seq()
      local now = uv.hrtime()
      esc_run = (now - last_esc_ns < 1.5e9) and esc_run + 1 or 1
      last_esc_ns = now
      push("n", "ESC", esc_run > 1 and ("again in normal mode (x" .. esc_run .. " within 1.5s)")
        or "in normal mode (nothing to leave)", where())
    else
      push(mode, "ESC", "", where())
    end
    return
  end

  if mode == "i" or mode == "R" or mode == "c" or mode == "t" then
    if special then
      flush_typed(mode)
      push(mode, "key", k, mode ~= "c" and where() or nil)
    else
      typed_count = typed_count + 1
    end
    return
  end

  if mode == "n" then
    -- collect a quick run of keys (dd, gg, 3j, <Space>tw...) into one line
    normal_seq[#normal_seq + 1] = k
    last_nkey_ns = uv.hrtime()
    if seq_timer then seq_timer:stop() else seq_timer = uv.new_timer() end
    seq_timer:start(400, 0, vim.schedule_wrap(flush_seq))
    return
  end

  flush_seq()
  push(mode, "key", k, where())
end

local MODE_NAMES = { n = "normal", i = "insert", v = "visual", V = "visual-line", ["\22"] = "visual-block",
  c = "cmdline", t = "terminal", R = "replace", s = "select", S = "select-line", ["\19"] = "select-block" }
local function mode_name(m)
  if m:sub(1, 2) == "no" then return "operator" end
  if m == "niI" then return "normal (Ctrl+O)" end
  return MODE_NAMES[m:sub(1, 1)] or m
end

local function autocmds()
  api.nvim_create_autocmd("ModeChanged", { group = group, callback = function()
    if not enabled then return end
    local ev = vim.v.event
    local old, new = ev.old_mode or "?", ev.new_mode or "?"
    if old:sub(1, 2) == "no" or new:sub(1, 2) == "no" then return end -- d/c/y waiting: shown in the key line
    flush_seq(); flush_typed(short_mode(old))
    push(short_mode(old) .. ">" .. short_mode(new), "mode", mode_name(old) .. " -> " .. mode_name(new), where())
  end })

  api.nvim_create_autocmd("CmdlineLeave", { group = group, callback = function()
    if not enabled then return end
    local ct = vim.fn.getcmdtype()
    local line = vim.fn.getcmdline()
    typed_count = 0
    push("c", "cmd", (vim.v.event.abort and "(cancelled) " or "") .. ct .. line)
  end })

  api.nvim_create_autocmd("InsertLeave", { group = group, callback = function(a)
    insert_tick[a.buf] = vim.b[a.buf].changedtick
  end })

  -- Text changed while in normal mode: the tell-tale of an accidental command.
  api.nvim_create_autocmd("TextChanged", { group = group, callback = function(a)
    if not enabled or vim.bo[a.buf].buftype ~= "" then return end
    local tick = vim.b[a.buf].changedtick
    if insert_tick[a.buf] == tick then return end           -- the edit was typed in Insert mode
    if uv.hrtime() - last_nkey_ns > 1e9 then return end      -- no key just now: formatter, plugin, undo file
    flush_seq()
    push("n", "EDIT", "normal-mode change (tick " .. vim.b[a.buf].changedtick .. ")", where())
  end })

  api.nvim_create_autocmd("BufEnter", { group = group, callback = function()
    if not enabled then return end
    flush_seq()
    push(short_mode(api.nvim_get_mode().mode), "buf", "entered", where())
  end })

  api.nvim_create_autocmd("VimLeavePre", { group = group, callback = function()
    if enabled then push("-", "end", "Neovim quit"); write() end
  end })
end

function M.set(on)
  on = not not on
  if on == enabled then return end
  if on then
    enabled = true
    push("-", "start", "logging on, Neovim " .. tostring(vim.version()) .. ", pid " .. uv.os_getpid())
  else
    push("-", "stop", "logging off")
    write()
    enabled = false
  end
  pcall(vim.fn.mkdir, dir, "p")
  pcall(vim.fn.writefile, { on and "1" or "0" }, flagfile)
end

function M.enabled() return enabled end
function M.path() return logfile end

function M.setup()
  vim.on_key(on_key, ns)
  autocmds()
  flush_timer = uv.new_timer()
  flush_timer:start(2000, 2000, vim.schedule_wrap(write))

  -- On unless it was turned off (the flag file says 0).
  local ok, f = pcall(vim.fn.readfile, flagfile)
  M.set(not (ok and f[1] == "0"))

  vim.keymap.set("n", "<leader>tL", function()
    M.set(not enabled)
    vim.notify("Key logging " .. (enabled and "on: " .. logfile or "off"))
  end, { desc = "Toggle key logging (Esc / mode / command log)" })

  api.nvim_create_user_command("KeyLog", function(o)
    local sub, rest = o.fargs[1], table.concat(vim.list_slice(o.fargs, 2), " ")
    if sub == nil or sub == "toggle" then M.set(not enabled)
    elseif sub == "on" then M.set(true)
    elseif sub == "off" then M.set(false)
    elseif sub == "open" then write(); vim.cmd("tabnew " .. vim.fn.fnameescape(logfile)); vim.cmd("normal! G"); return
    elseif sub == "mark" then push("-", "MARK", rest ~= "" and rest or "(mark)"); write()
      vim.notify("Marked in the key log"); return
    elseif sub == "clear" then pending = {}; pcall(vim.fn.writefile, {}, logfile)
    elseif sub == "path" then vim.notify(logfile); return
    else return vim.notify("KeyLog: on | off | toggle | open | mark <note> | clear | path", vim.log.levels.WARN) end
    vim.notify("Key logging " .. (enabled and "on: " .. logfile or "off"))
  end, { nargs = "*", complete = function() return { "on", "off", "toggle", "open", "mark", "clear", "path" } end,
    desc = "Key / mode logging" })
end

return M
