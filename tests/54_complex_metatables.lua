---@class Complex
---@field r number
---@field i number
Complex = {}
Complex.__index = Complex

function Complex:new(a,b)
	return setmetatable({r = a, i = b}, self)
end

function Complex.__add(a,b)
	-- if type(a) == 'number' and type(b) == 'number' then
	if type(a) == 'number' then
		return Complex:new(a + b.r, b.i)
	elseif type(b) == 'number' then
		return Complex:new(a.r + b, a.i)
	else
		return Complex:new(a.r + b.r, a.i + b.i)
	end
end

function Complex.__mul(a,b)
	if type(a) == 'number' then
		return Complex:new(a * b.r, a * b.i)
	elseif type(b) == 'number' then
		return Complex:new(a.r * b, a.i * b)
	else
		return Complex:new(a.r * b.r - a.i * b.i, a.r * b.i + a.i * b.r)
	end
end

function Complex:__tostring()
	local sign = self.i < 0 and '-' or '+'
	return tostring(self.r) .. ' ' .. sign .. ' ' .. tostring(math.abs(self.i)) .. 'i'
end

print(Complex:new(5, 6) + Complex:new(3,4))

print((Complex:new(6,2) + Complex:new(1,2)) * Complex:new(6,2) * 2)


-- jk this isn't actually just a complex number test

local backing = {data = 'yay it\'s the data!', other_data = 'more data that is in here', data3 = 'yup it works'}
local mt = {__index = backing}

local t = setmetatable({}, mt)

print(t.data)

for i = 1,40 do -- evil shit
	t = setmetatable({}, {__index = t})
end

print(t.other_data)

local callc = 0
for i = 1,20 do
	local ot = t
	t = setmetatable({}, {__index = function(ta,k) callc = callc + 1 return ot[k] end}) -- buncha closures with upvalues. no probs
end

print(t.data3)
print(callc)

backing.yea = 3
print(t.yea)
