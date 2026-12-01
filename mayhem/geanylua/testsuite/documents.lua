-- walk the open documents, activate each, query them
local n = geany.count()
for f in geany.documents() do
  geany.activate(f)
  local t = geany.fileinfo()
  if t then local s = t.name .. t.ext .. t.path end
end
geany.activate(2)
local name = geany.filename()
geany.settype("C")
geany.newfile("new.c", "C")
geany.newfile()
