const translations = [...document.querySelectorAll('[data-ru]')].map(node => ({
  node, en: node.textContent, ru: node.dataset.ru
}));
const lang = document.getElementById('lang');
function setLanguage(ru) {
  document.documentElement.lang = ru ? 'ru' : 'en';
  lang.textContent = ru ? 'EN' : 'RU';
  lang.setAttribute('aria-label', ru ? 'Switch to English' : 'Переключить на русский');
  for (const link of document.querySelectorAll('[data-guide]')) {
    link.href = `https://github.com/Lujker/wsl-pulse/blob/main/docs/guides/${link.dataset.guide}${ru ? '.ru' : ''}.md`;
  }
  for (const [id, file] of Object.entries({overview: 'overview', events: 'events', workflow: 'board', explorer: 'explorer'})) {
    const link = document.getElementById(id);
    link.href = file + (ru ? '-ru.png' : '.png');
    link.querySelector('img').src = link.href;
  }
  for (const item of translations) item.node.textContent = ru ? item.ru : item.en;
}
const requested = new URLSearchParams(location.search).get('lang');
setLanguage(requested === 'ru');
lang.addEventListener('click', () => setLanguage(document.documentElement.lang !== 'ru'));

const buttons = document.querySelectorAll('[data-view]');
for (const button of buttons) {
  button.addEventListener('click', () => {
    document.querySelector('.bar').classList.toggle('compact', button.dataset.view === 'compact');
    for (const other of buttons) other.setAttribute('aria-pressed', String(other === button));
  });
}

const demos = document.querySelectorAll('[data-demo]');
for (const tab of demos) {
  tab.addEventListener('click', () => {
    for (const item of demos) {
      item.setAttribute('aria-pressed', String(item === tab));
      document.getElementById(item.dataset.demo).hidden = item !== tab;
    }
  });
}
