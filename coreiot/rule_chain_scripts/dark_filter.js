// Script Filter: Dark room with someone at the desk -> Turn on the lamp (relay 1 on smart-desk-actuator)
return msg.light !== undefined && msg.light < 20 && msg.presence === true;
