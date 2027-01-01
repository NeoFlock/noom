local x = 1
local i = 0
local a, b, c, d, e, f, g, h, j, k = 0, 0, 0, 0, 0, 0, 0, 0, 0, 0

while x < 2^10 do
	x = x * 2
	i = i + 1
	while i < 10000 do
		i = i + 3
		a = a + 1
		while a < 40 do
			a = a + 1
			b = b + 2
			while b < 47348 do
				b = b * 2
				c = c + 5
				while c < 20335 do
					c = c + 5
					d = d + 7
					while d < 1426 do
						d = d + 7
						e = e + 11
						while e < 23252 do
							e = e + 11
							f = f + 13
							while f < 2246 do
								f = f + 13
								g = g + 17
								while g < f * 242535 do
									g = g + 17
									h = h + 19
									while h < 347478 do
										h = h + 19
										j = j + 23
										k = k + 29
									end
								end
							end
						end
					end
				end
			end
		end
	end
end

print(x, i, a, b, c, d, e, f, g, h, j, k)
