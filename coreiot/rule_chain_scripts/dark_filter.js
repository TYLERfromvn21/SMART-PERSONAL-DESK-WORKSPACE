// Script Filter: phong toi va co nguoi ngoi -> bat den ban (relay 1 tren YoloUNO 2 / smart-desk-actuator)
return msg.light !== undefined && msg.light < 20 && msg.presence === true;
