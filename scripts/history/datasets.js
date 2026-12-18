// The historical datasets the authoring scripts can write (phase 4.6).
//   node scripts/history/run.js <root> [dataset]          default 1444
//   node scripts/history/wikidata_rulers.js [--dataset ID]
// A regional dataset describes only the provinces of its census subregions; the
// rest of the world is outside its scenario (aeternum_history keeps them out).
'use strict';

const DATASETS = {
  1444: {
    dir: 'data/history/1444', start: '1444-01-01', titles: 'build/history_titles.txt',
    modules: ['catalogs', 'europe', 'africa', 'asia', 'americas', 'oceania', 'heads'],
  },
  italia_1492: {
    dir: 'data/history/italia_1492', start: '1492-01-01', titles: 'build/history_titles_italia_1492.txt',
    modules: ['catalogs', 'italia_1492'], coverage: 'regional', subregions: ['europe/italia'],
  },
};

const MONTHS = ['gennaio', 'febbraio', 'marzo', 'aprile', 'maggio', 'giugno', 'luglio', 'agosto', 'settembre', 'ottobre', 'novembre', 'dicembre'];
// "1444-01-01" -> "1° gennaio 1444"
function dayLabel(iso) {
  const [y, m, d] = iso.split('-').map(Number);
  return `${d === 1 ? '1°' : d} ${MONTHS[m - 1]} ${y}`;
}

function dataset(id) {
  const d = DATASETS[id || 1444];
  if (!d) throw new Error('unknown dataset ' + id + ' (known: ' + Object.keys(DATASETS).join(', ') + ')');
  return { id: String(id || 1444), ...d };
}

module.exports = { dataset, dayLabel };
