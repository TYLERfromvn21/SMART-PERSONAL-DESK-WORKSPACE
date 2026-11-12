// Script Filter: phong toi va co nguoi ngoi -> bat den ban (relay 1 tren board Tasmota)
return msg.light !== undefined && msg.light < 20 && msg.presence === true;
