// Script Filter: nhiet do cao va quat dang tat
return msg.temperature !== undefined && msg.temperature >= 30 && msg.fan === false;
