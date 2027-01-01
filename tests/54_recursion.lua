local ping, pong

ping = function(i)
	if i == 0 then return "ping" else return pong(i - 1) end
end

pong = function(i)
	if i == 0 then return "pong" else return ping(i - 1) end
end

print(ping(100))
print(ping(1299))
print(ping(234))
print(pong(46))
print(pong(97))
print(pong(124))
