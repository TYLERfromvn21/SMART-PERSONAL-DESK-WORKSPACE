// Script Filter: phong sang lai (>= 30%) hoac khong con ai ngoi -> tat den ban (relay 1)
// 20% (bat) / 30% (tat): khoang tre de den khong bat tat lien tuc
return msg.light !== undefined && (msg.light >= 30 || msg.presence === false);
