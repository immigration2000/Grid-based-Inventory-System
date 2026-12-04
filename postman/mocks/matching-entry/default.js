// Local fault-injection stand-in from DeltaForceServer/Contracts/OpenApi/backend.v1.json.
const http = require('http');
const snapshot = {"schemaVersion":1,"definitionVersion":"sha256:344571e032ad5ff6e5a37e7bff123978070d3bda94b94106dbfb2ed992b30997","rulesVersion":"inventory-v1","inventoryScope":"persistent:self","revision":"1","items":[{"itemId":"751929aa-db37-4ac8-9d96-41b4723d541d","definitionId":"11080001001","quantity":1,"maxDurability":0,"currentDurability":0,"location":{"type":"Grid","containerId":"ad835646-500f-4765-acab-f9874a942ab9","gridIndex":0,"cellPosition":{"x":7,"y":0},"rotated":false,"slotTag":null}},{"itemId":"7b031da2-99d9-42f6-9d28-fc270feed5aa","definitionId":"18010000006","quantity":1,"maxDurability":0,"currentDurability":0,"location":{"type":"Grid","containerId":"ad835646-500f-4765-acab-f9874a942ab9","gridIndex":0,"cellPosition":{"x":0,"y":16},"rotated":false,"slotTag":null}},{"itemId":"981b6a46-d9f3-47ec-834e-e56b87766c25","definitionId":"11010006002","quantity":1,"maxDurability":0,"currentDurability":0,"location":{"type":"Grid","containerId":"ad835646-500f-4765-acab-f9874a942ab9","gridIndex":0,"cellPosition":{"x":0,"y":0},"rotated":false,"slotTag":null}},{"itemId":"a7fe936a-1ac4-4631-b2c6-ee354167bd8c","definitionId":"11050005001","quantity":1,"maxDurability":0,"currentDurability":0,"location":{"type":"Grid","containerId":"ad835646-500f-4765-acab-f9874a942ab9","gridIndex":0,"cellPosition":{"x":3,"y":0},"rotated":false,"slotTag":null}},{"itemId":"b345a54e-ec02-4235-97b8-2fd2b34021f9","definitionId":"37100200001","quantity":30,"maxDurability":0,"currentDurability":0,"location":{"type":"Grid","containerId":"ad835646-500f-4765-acab-f9874a942ab9","gridIndex":0,"cellPosition":{"x":0,"y":5},"rotated":false,"slotTag":null}},{"itemId":"ca0fb0e0-f54d-40a4-8af6-403865da0891","definitionId":"18010000006","quantity":1,"maxDurability":0,"currentDurability":0,"location":{"type":"Grid","containerId":"ad835646-500f-4765-acab-f9874a942ab9","gridIndex":0,"cellPosition":{"x":0,"y":18},"rotated":false,"slotTag":null}},{"itemId":"d0489148-db3c-4ec4-b542-6b3e90bfa6e0","definitionId":"37100200001","quantity":10,"maxDurability":0,"currentDurability":0,"location":{"type":"Grid","containerId":"ad835646-500f-4765-acab-f9874a942ab9","gridIndex":0,"cellPosition":{"x":1,"y":5},"rotated":false,"slotTag":null}}],"containers":[{"containerId":"751929aa-db37-4ac8-9d96-41b4723d541d","ownerItemId":"751929aa-db37-4ac8-9d96-41b4723d541d","layoutId":"Backpack_Sling_11080001001","storageTag":"Storage.Backpack","level":0,"isAccessible":false,"grids":[{"width":2,"height":3}]},{"containerId":"ad835646-500f-4765-acab-f9874a942ab9","ownerItemId":null,"layoutId":"Stash_Main_00","storageTag":"Storage.Stash.Main","level":0,"isAccessible":true,"grids":[{"width":9,"height":35}]}],"slots":[{"slotTag":"Slot.Armor","itemId":null},{"slotTag":"Slot.Backpack","itemId":null},{"slotTag":"Slot.ChestRig","itemId":null},{"slotTag":"Slot.Helmet","itemId":null},{"slotTag":"Slot.KeyHolder","itemId":null},{"slotTag":"Slot.Melee","itemId":null},{"slotTag":"Slot.Primary01","itemId":null},{"slotTag":"Slot.Primary02","itemId":null},{"slotTag":"Slot.SafeBox","itemId":null},{"slotTag":"Slot.Sidearm","itemId":null}]};
const self = '11111111-1111-4111-8111-111111111111';
const peers = ['22222222-2222-4222-8222-222222222222', '33333333-3333-4333-8333-333333333333'];
const server = http.createServer(async (req, res) => {
  const path = new URL(req.url, 'http://localhost').pathname;
  const send = (code, value) => {
    res.writeHead(code, { 'Content-Type': 'application/json' });
    res.end(value === undefined ? '' : JSON.stringify(value));
  };
  const state = (await pm.state.get('matching-entry.state')) || { active: false, requestId: null, polls: 0, reserveCalls: 0 };
  const save = () => pm.state.set('matching-entry.state', state);
  const reservation = () => ({
    raidId: '44444444-4444-4444-8444-444444444444', entryId: '55555555-5555-4555-8555-555555555555',
    mapId: 'beacon', status: state.active ? 'Reserved' : 'Cancelled', createdAt: '2026-12-02T00:00:00Z'
  });
  if (req.method === 'GET' && path === '/health/ready') return send(200, { status: 'Ready' });
  if (req.method === 'POST' && path === '/api/auth/login') {
    return send(200, { playerId: self, userId: 'demo', token: 'a'.repeat(64), expiresAt: '2040-01-01T00:00:00Z' });
  }
  if (req.method === 'GET' && path === '/api/inventory') return send(200, snapshot);
  if (req.method === 'POST' && path === '/api/raids/listen/reservations') {
    const body = typeof req.body === 'string' ? JSON.parse(req.body) : req.body;
    if (!body || !body.requestId || body.mapId !== 'beacon') return send(400, { errorCode: 'InvalidRequest' });
    if (state.requestId && state.requestId !== body.requestId) return send(409, { errorCode: 'RequestPayloadMismatch' });
    state.requestId = body.requestId; state.active = true; state.reserveCalls += 1; await save();
    // Commit once, then fail the response; the next POST must use the same requestId.
    if (state.reserveCalls === 1) return send(503, { errorCode: 'DependencyUnavailable', retryable: true });
    return send(201, reservation());
  }
  if (req.method === 'GET' && path === '/api/raids/listen/current-match') {
    if (!state.active) return send(404, { errorCode: 'EntryNotFound' });
    state.polls += 1; await save();
    if (state.polls === 2) return send(503, { errorCode: 'DependencyUnavailable', retryable: true });
    const players = state.polls === 1 ? [peers[0], peers[1], peers[1]] : [self, ...peers];
    return send(200, { status: 'Ready', reservation: reservation(), match: {
      matchId: '66666666-6666-4666-8666-666666666666', hostPlayerId: self,
      playerIds: players, createdAt: '2026-12-02T00:00:01Z'
    } });
  }
  if (req.method === 'GET' && path === '/api/raids/current-entry') {
    return state.active ? send(200, reservation()) : send(404, { errorCode: 'EntryNotFound' });
  }
  if (req.method === 'POST' && path === '/api/raids/44444444-4444-4444-8444-444444444444/entry/cancel') {
    state.active = false; await save(); return send(200, reservation());
  }
  if (req.method === 'POST' && path === '/api/auth/logout') return send(204);
  return send(501, { errorCode: 'NotModeledByMatchingEntrySimulation' });
});
server.listen(process.env.PORT || 4500);

