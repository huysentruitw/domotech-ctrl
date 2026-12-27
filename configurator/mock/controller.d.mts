export interface MockController {
  handle(method: string, path: string, body?: string | Uint8Array, headers?: Record<string, string | string[] | undefined>): [number, string];
  readonly filters: ReadonlyArray<{ id: string; name: string; type: string; connections: string; settings?: string; members?: string }>;
  readonly modules: ReadonlyArray<{ type: string; address: number; data: number; settings?: string }>;
  readonly irCodes: ReadonlyMap<number, { name: string; code: string }>;
}

export function createMockController(options?: { restartMs?: number }): MockController;
