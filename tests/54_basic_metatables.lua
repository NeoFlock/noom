local mt = {__index = function(table, k) return k end}

local t = {}
setmetatable(t, mt)

print(t.hello)
print(t['wowie it\'s so metatable'])

mt.__index = {a = 5, b = 7}

print(t.a + t.b)

mt.__add = function(a,b) return 273 + b end

print(t + 12)

mt.__concat = function(a,b) return 'hello, ' .. b end
print(t .. 'world!')
mt.__concat = function(a,b) return a end
print('test' .. t)

mt.__tostring = function() return "boohoo" end
print(t)
