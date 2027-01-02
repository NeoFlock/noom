local its = 0
for i = 1,20,2 do
	its = its + 1

	if i < 1 then print("WRONGG!!!") end
	if i > 19 then print('wrong!!') end
end
print(its)

for i = 20,1,-3 do
	print(i)
end

for j = 1,10 do
	local sum = 0
	for k = 10,1,-1 do
		sum = sum + k*j
	end
	print(sum)
end
