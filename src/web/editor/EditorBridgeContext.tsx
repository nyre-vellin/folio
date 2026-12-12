import React, { createContext, useContext } from 'react';

export interface EditorBridgeContextValue {
  renderInlineDatabase: (databaseId: string) => React.ReactNode;
}

const EditorBridgeContext = createContext<EditorBridgeContextValue>({
  renderInlineDatabase: () => null,
});

export const EditorBridgeProvider: React.FC<{
  renderInlineDatabase: (databaseId: string) => React.ReactNode;
  children: React.ReactNode;
}> = ({ renderInlineDatabase, children }) => (
  <EditorBridgeContext.Provider value={{ renderInlineDatabase }}>
    {children}
  </EditorBridgeContext.Provider>
);

export function useEditorBridge(): EditorBridgeContextValue {
  return useContext(EditorBridgeContext);
}
