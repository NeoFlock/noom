local t = {}

t.a = 5
print(t['a'])

t.a = 2
print(t.a)

t[#t+1] = 'a'
t[#t+1] = 'b'
t[#t+1] = 'c'

print(t[1],t[2],t[3])

local t2 = {t1 = t}

print(t2.t1.a)
t.a = 7
print(t2.t1.a)

print(#t)
