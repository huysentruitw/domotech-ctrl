export interface MockController {
  handle(method: string, path: string, body?: string, headers?: Record<string, string | string[] | undefined>): [number, string];
  readonly filters: ReadonlyArray<{ id: string; name: string; type: string; connections: string; settings?: string }>;
  readonly modules: ReadonlyArray<{ type: string; address: number; data: number }>;
}

export function createMockController(): MockController;
