-- Eventi di corte (docs/scripting.md). Ogni mese il gioco prova ogni evento su
-- ogni Stato con territorio. `condition(ctx)` decide, `effect(ctx)` chiede gli
-- effetti; il gioco li applica solo se l'effetto finisce senza errori.
--
-- Il contesto `ctx` (solo lettura): tag, name, year, month, player, stability,
-- treasury (ducati), at_war, allies (sigle), ruler {name, age, historical},
-- heir {name, age, relation} o nil. Metodi (con i due punti: ctx:metodo(...)):
-- has_trait(id), opinion_of(sigla), chance(per mille) dal flusso casuale della campagna.
-- Effetti consentiti: ctx:add_stability(punti, al massimo 0,5),
-- ctx:change_opinion(sigla, punti: che cosa quello Stato pensa di questo, al massimo 20),
-- ctx:log(testo). Il contesto è in sola lettura e vale solo durante la sua chiamata.
-- `once = true`: una volta per Stato; `cooldown_years = N`: al massimo una volta in N anni.

events = {
	{
		id = "giuramento_erede",
		once = true,
		condition = function(ctx)
			return ctx.heir ~= nil and ctx.heir.age >= 16 and ctx.ruler ~= nil
		end,
		effect = function(ctx)
			ctx:add_stability(0.25)
			ctx:log(ctx.heir.name .. " (" .. ctx.heir.relation .. ") giura davanti alla corte come erede di " .. ctx.ruler.name)
		end,
	},
	{
		id = "ambasceria_cortese",
		cooldown_years = 5,
		condition = function(ctx)
			return ctx:has_trait("diplomatico") and not ctx.at_war and #ctx.allies > 0 and ctx:chance(250)
		end,
		effect = function(ctx)
			for _, ally in ipairs(ctx.allies) do
				ctx:change_opinion(ally, 10)
			end
			ctx:log("un'ambasceria di " .. ctx.ruler.name .. " porta doni e lettere agli alleati")
		end,
	},
	{
		id = "consiglio_di_guerra",
		cooldown_years = 4,
		condition = function(ctx)
			return ctx.at_war and ctx:has_trait("aggressivo") and ctx.stability < 1.0 and ctx:chance(300)
		end,
		effect = function(ctx)
			ctx:add_stability(0.2)
			ctx:log("il consiglio di guerra di " .. ctx.ruler.name .. " stringe la corte attorno al sovrano")
		end,
	},
	{
		id = "sovrano_anziano",
		once = true,
		condition = function(ctx)
			return ctx.ruler ~= nil and ctx.ruler.age >= 66 and ctx.heir ~= nil
		end,
		effect = function(ctx)
			ctx:add_stability(-0.2)
			ctx:log("la corte guarda già all'erede " .. ctx.heir.name .. ": " .. ctx.ruler.name .. " ha " .. ctx.ruler.age .. " anni")
		end,
	},
}
