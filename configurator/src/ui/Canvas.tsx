import {
  Background,
  BackgroundVariant,
  Controls,
  MiniMap,
  Panel,
  ReactFlow,
  useConnection,
  useNodesInitialized,
  useReactFlow,
  type Edge,
  type OnConnectEnd,
} from '@xyflow/react';
import { LayoutGrid, Maximize } from 'lucide-react';
import { useCallback, useEffect, useMemo, useRef, type DragEvent } from 'react';

import { pinKey } from '../api/model';
import { applyIrCodes, edgeId, filterNodeId, findPin, isMappingApplied, moduleNodeId, resolveConnection, type ConnectionRequest } from '../domain/draft';
import { NODE_WIDTH } from '../domain/layout';
import { highlightConnected, type Highlight } from '../domain/overview';
import { useStore, type AppNode } from '../state/store';
import { HighlightContext, useModulesWithIrCodes, useSelectedNodeIds } from './hooks';
import { valueTypeClass } from './labels';
import { nodeTypes } from './nodes';

export const FILTER_DRAG_TYPE = 'application/x-domotech-filter';

function useHighlight(): Highlight | null {
  const draft = useStore((s) => s.draft);
  const selectedNodeIds = useSelectedNodeIds();
  const selectedEdgeIds = useStore((s) => s.selectedEdgeIds);
  const connecting = useConnection((connection) => connection.inProgress);

  // A new wire can go to any module or filter, so show them all while drawing one
  return useMemo(
    () => (connecting ? null : highlightConnected(selectedNodeIds, selectedEdgeIds, draft)),
    [connecting, selectedNodeIds, selectedEdgeIds, draft],
  );
}

function useEdges(highlight: Highlight | null): Edge[] {
  const draft = useStore((s) => s.draft);
  const deviceFilters = useStore((s) => s.deviceFilters);
  const modules = useModulesWithIrCodes();
  const filterTypes = useStore((s) => s.filterTypes);
  const selectedEdgeIds = useStore((s) => s.selectedEdgeIds);

  return useMemo(() => {
    const selected = new Set(selectedEdgeIds);
    const edges: Edge[] = [];

    for (const filter of draft) {
      const type = filterTypes.find((t) => t.type === filter.type);
      for (const mapping of filter.connections) {
        const module = modules.find((m) => m.address === mapping.address);
        const filterPin = findPin(type, mapping.local);
        if (!module || !filterPin || !findPin(module, mapping.remote)) continue;

        const pending = !isMappingApplied(deviceFilters, filter, mapping);
        const fromFilter = mapping.local.direction === 'O';
        const id = edgeId(filter.key, mapping);
        const faded = highlight !== null && !highlight.edgeIds.has(id);
        edges.push({
          id,
          source: fromFilter ? filterNodeId(filter.key) : moduleNodeId(mapping.address),
          sourceHandle: fromFilter ? pinKey(mapping.local) : pinKey(mapping.remote),
          target: fromFilter ? moduleNodeId(mapping.address) : filterNodeId(filter.key),
          targetHandle: fromFilter ? pinKey(mapping.remote) : pinKey(mapping.local),
          className: `wire ${valueTypeClass(filterPin.valueType)}${pending ? ' pending' : ''}${faded ? ' faded' : ''}`,
          animated: pending,
          selected: selected.has(id),
        });
      }
    }

    return edges;
  }, [draft, deviceFilters, modules, filterTypes, selectedEdgeIds, highlight]);
}

export function Canvas() {
  const nodes = useStore((s) => s.nodes);
  const busy = useStore((s) => s.busy);
  const onNodesChange = useStore((s) => s.onNodesChange);
  const onEdgesChange = useStore((s) => s.onEdgesChange);
  const connect = useStore((s) => s.connect);
  const addFilter = useStore((s) => s.addFilter);
  const tidyUp = useStore((s) => s.tidyUp);
  const explainRejectedConnection = useStore((s) => s.explainRejectedConnection);
  const host = useStore((s) => s.host);
  const highlight = useHighlight();
  const edges = useEdges(highlight);
  const { screenToFlowPosition, fitView } = useReactFlow();

  const nodesInitialized = useNodesInitialized();
  const framedHost = useRef<string | null>(null);
  useEffect(() => {
    if (!nodesInitialized || nodes.length === 0 || framedHost.current === host) return;
    framedHost.current = host;
    void fitView({ padding: '5%' });
  }, [nodesInitialized, nodes.length, host, fitView]);

  const isValidConnection = useCallback((connection: Edge | ConnectionRequest) => {
    const { draft, modules, irCodes, filterTypes } = useStore.getState();
    return resolveConnection(connection as ConnectionRequest, { draft, modules: applyIrCodes(modules, irCodes), filterTypes }).ok;
  }, []);

  const onConnectEnd: OnConnectEnd = useCallback(
    (_event, state) => {
      if (state.isValid !== false || !state.fromHandle || !state.toHandle || !state.fromNode || !state.toNode) return;
      const fromSource = state.fromHandle.type === 'source';
      explainRejectedConnection({
        source: fromSource ? state.fromNode.id : state.toNode.id,
        sourceHandle: fromSource ? (state.fromHandle.id ?? null) : (state.toHandle.id ?? null),
        target: fromSource ? state.toNode.id : state.fromNode.id,
        targetHandle: fromSource ? (state.toHandle.id ?? null) : (state.fromHandle.id ?? null),
      });
    },
    [explainRejectedConnection],
  );

  const onDragOver = useCallback((event: DragEvent) => {
    if (!event.dataTransfer.types.includes(FILTER_DRAG_TYPE)) return;
    event.preventDefault();
    event.dataTransfer.dropEffect = 'copy';
  }, []);

  const onDrop = useCallback(
    (event: DragEvent) => {
      const type = event.dataTransfer.getData(FILTER_DRAG_TYPE);
      if (!type) return;
      event.preventDefault();
      const position = screenToFlowPosition({ x: event.clientX, y: event.clientY });
      addFilter(type, { x: position.x - NODE_WIDTH / 2, y: position.y - 20 });
    },
    [addFilter, screenToFlowPosition],
  );

  return (
    <HighlightContext value={highlight}>
      <ReactFlow<AppNode>
        nodes={nodes}
        edges={edges}
        nodeTypes={nodeTypes}
        onNodesChange={onNodesChange}
        onEdgesChange={onEdgesChange}
        onConnect={connect}
        onConnectEnd={onConnectEnd}
        isValidConnection={isValidConnection}
        onDrop={onDrop}
        onDragOver={onDragOver}
        nodesConnectable={!busy}
        nodesDraggable={!busy}
        elementsSelectable={!busy}
        deleteKeyCode={busy ? null : ['Delete', 'Backspace']}
        minZoom={0.15}
        maxZoom={2}
        snapToGrid
        snapGrid={[10, 10]}
        connectionRadius={28}
      >
        <Background variant={BackgroundVariant.Dots} gap={20} size={1.2} />
        <Controls showInteractive={false} />
        <MiniMap
          pannable
          zoomable
          nodeBorderRadius={6}
          nodeClassName={(node) => `${node.type === 'filter' ? 'minimap-filter' : 'minimap-module'}${highlight && !highlight.nodeIds.has(node.id) ? ' faded' : ''}`}
        />
        <Panel position="top-right" className="canvas-tools">
          <button
            className="tool-button"
            onClick={(event) => {
              const canvas = event.currentTarget.closest('.react-flow');
              tidyUp(canvas ? canvas.clientWidth / canvas.clientHeight : undefined);
              void fitView({ padding: '5%', duration: 300 });
            }}
            title="Arrange the filters around the modules they drive"
          >
            <LayoutGrid size={15} /> Tidy up
          </button>
          <button className="tool-button" onClick={() => fitView({ padding: '5%', duration: 300 })} title="Fit everything in view">
            <Maximize size={15} />
          </button>
        </Panel>
      </ReactFlow>
    </HighlightContext>
  );
}
