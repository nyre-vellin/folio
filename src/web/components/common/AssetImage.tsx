import React, { useEffect, useState } from 'react';
import { FOLIO_ASSET_PREFIX, resolveAssetUrl } from '../../core/storage';

interface AssetImageProps extends React.ImgHTMLAttributes<HTMLImageElement> {
  src: string;
}

export const AssetImage: React.FC<AssetImageProps> = ({ src, alt = '', ...rest }) => {
  const [resolvedSrc, setResolvedSrc] = useState<string>(() =>
    src.startsWith(FOLIO_ASSET_PREFIX) ? '' : src
  );

  useEffect(() => {
    let active = true;
    if (!src.startsWith(FOLIO_ASSET_PREFIX)) {
      setResolvedSrc(src);
      return;
    }
    resolveAssetUrl(src).then((url) => {
      if (active) setResolvedSrc(url);
    });
    return () => {
      active = false;
    };
  }, [src]);

  if (!resolvedSrc) {
    return <div className={`bg-[var(--sidebar-bg)] ${rest.className ?? ''}`} aria-hidden="true" />;
  }

  return <img src={resolvedSrc} alt={alt} referrerPolicy="no-referrer" {...rest} />;
};
