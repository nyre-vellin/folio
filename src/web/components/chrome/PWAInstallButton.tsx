import React, { useState } from 'react';
import { MonitorDown, Share, X } from 'lucide-react';
import { usePWAInstall } from '../../hooks/usePWAInstall';

export const PWAInstallButton: React.FC = () => {
  const { isInstallable, isInstalled, isIos, promptInstall } = usePWAInstall();
  const [showIosTip, setShowIosTip] = useState(false);

  if (isInstalled || (!isInstallable && !isIos)) return null;

  const handleClick = async () => {
    if (isInstallable) {
      await promptInstall();
    } else if (isIos) {
      setShowIosTip((v) => !v);
    }
  };

  return (
    <div className="relative">
      <button
        type="button"
        onClick={handleClick}
        className="flex h-[30px] w-full items-center gap-2 rounded-md px-2 text-[13px] text-[var(--muted-foreground)] hover:bg-[var(--surface-hover)] hover:text-[var(--foreground)] transition-colors"
      >
        <MonitorDown className="h-3.5 w-3.5" />
        <span>Install Desktop App</span>
      </button>

      {showIosTip && isIos && (
        <>
          <div className="fixed inset-0 z-30" onClick={() => setShowIosTip(false)} />
          <div className="absolute bottom-9 left-0 z-40 w-56 rounded-lg border border-[var(--border)] bg-[var(--popover-bg)] p-2.5 text-xs text-[var(--foreground)] notion-popover">
            <div className="flex items-center justify-between gap-2 font-medium">
              <span className="inline-flex items-center gap-1.5">
                <Share className="h-3.5 w-3.5 text-[var(--accent)]" />
                Install Folio
              </span>
              <button
                type="button"
                aria-label="Close install hint"
                onClick={() => setShowIosTip(false)}
                className="rounded p-0.5 text-[var(--muted-foreground)] hover:bg-[var(--surface-hover)]"
              >
                <X className="h-3 w-3" />
              </button>
            </div>
            <p className="mt-1.5 text-[11.5px] leading-relaxed text-[var(--muted-foreground)]">
              Tap the browser Share icon, then select <strong>Add to Home Screen</strong> to launch
              Folio offline in standalone mode.
            </p>
          </div>
        </>
      )}
    </div>
  );
};
