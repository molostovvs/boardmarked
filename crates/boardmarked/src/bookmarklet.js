(async () => {
  const id = (location.pathname.match(/^\/view\/(\w+)/) || [])[1];
  if (!/^(www\.)?shadertoy\.com$/.test(location.hostname) || !id) {
    return alert('boardmarked: open a shader on shadertoy.com first');
  }
  const show = (text, action) => {
    const box = document.createElement('button');
    box.textContent = text;
    box.style.cssText = 'position:fixed;z-index:99999;top:16px;left:50%;transform:translateX(-50%);padding:12px 20px;'
      + 'font:16px sans-serif;background:#1a1b26;color:#fff;border:1px solid #7aa2f7;border-radius:8px;cursor:pointer';
    box.onclick = () => { box.remove(); if (action) action(); };
    document.body.append(box);
    if (!action) setTimeout(() => box.remove(), 6000);
  };
  const copied = () => show('Copied. Now run: boardmarked import --clipboard --use');
  const failed = (error) => alert('boardmarked: cannot copy this shader (' + error.message + '). Are you signed in?');
  try {
    const answer = await fetch('/shadertoy', {
      method: 'POST',
      headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
      body: 's=' + encodeURIComponent(JSON.stringify({ shaders: [id] })),
    });
    const text = await answer.text();
    if (!answer.ok) throw new Error('HTTP ' + answer.status);
    if (!JSON.parse(text).length) throw new Error('the site returned nothing');
    const copy = () => navigator.clipboard.writeText(text);
    await copy().then(copied, () => show('Click here to copy this shader for boardmarked', () => copy().then(copied, failed)));
  } catch (error) {
    failed(error);
  }
})();
