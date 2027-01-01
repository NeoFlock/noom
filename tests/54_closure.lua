local function make_adder(a)
	return function(b) return a + b end
end

local z = make_adder(19)
local x = make_adder(24)

local a = {}
for i = 1, 100 do
	a[i] = make_adder(i)
end
print(
	make_adder(a[29](x(a[100](a[100](100)))))(z(a[35](z(2))))
)
