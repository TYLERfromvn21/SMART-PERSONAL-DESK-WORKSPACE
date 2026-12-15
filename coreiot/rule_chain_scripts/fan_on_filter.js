// Script Filter: Temperature is at or above the upper threshold and the fan is off.
return msg.temperature !== undefined && msg.temperature >= 30 && msg.fan === false;
