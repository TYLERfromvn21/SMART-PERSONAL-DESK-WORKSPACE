// Script Filter: Room is bright again (>= 30%) or the desk is unoccupied -> Turn off the lamp (relay 1).
// The 20% on and 30% off thresholds reduce repeated switching.
return msg.light !== undefined && (msg.light >= 30 || msg.presence === false);
