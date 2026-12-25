local kEscapes = {["&"] = "&amp;", ["<"] = "&lt;", [">"] = "&gt;", ['"'] = "&quot;"}

local kLongest = 30

local function escaped(text)
    return (text:gsub('[&<>"]', kEscapes))
end

local function split(text, pattern)
    local out = {}
    for part in text:gmatch(pattern) do
        if part ~= "" then
            out[#out + 1] = part
        end
    end
    return out
end

local function pieces(text)
    local out = {}
    for run, gap in text:gmatch("([^ ]*)( *)") do
        local parts = {}
        for _, word in ipairs(split(run, "[^_]*_?")) do
            local pattern = #word > kLongest and "[^.]*%.?" or ".*"
            for _, part in ipairs(split(word, pattern)) do
                parts[#parts + 1] = '<span class="run">' .. escaped(part) .. "</span>"
            end
        end
        out[#out + 1] = table.concat(parts, "<wbr>") .. gap
    end
    return table.concat(out)
end

local function code(element)
    return pandoc.RawInline("html", "<code>" .. pieces(element.text) .. "</code>")
end

local function bracket(element)
    if element.text:find("[", 1, true) then
        return pandoc.RawInline("html", (escaped(element.text):gsub("%[", "[<wbr>")))
    end
end

local function span(element)
    if element.classes:includes("type") then
        return element:walk({Str = bracket})
    end
end

if quarto.doc.is_format("html") then
    return {{Code = code, Span = span}}
end
return {}
