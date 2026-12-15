// Script Filter: Temperature is at or below the lower threshold and the fan is on.
return msg.temperature !== undefined && msg.temperature <= 28.5 && msg.fan === true;
