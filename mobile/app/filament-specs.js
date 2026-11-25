import { specifications } from '../lib/filament.mjs';

const groups = [
  {title:'Spool weight', keys:['nominalG','emptyG']},
  {title:'Print settings', keys:['diameter','nozzleMin','nozzleMax','bedMin','bedMax']}
];

export function SpecInputs({draft, field, disabled, id}) {
  return groups.map(({title, keys}) => <fieldset key={title} className="spec-section" disabled={disabled}>
    <legend>{title}</legend>
    {title === 'Spool weight' && <p className="spec-hint">Use the net weight printed on the package and the weight of the empty spool.</p>}
    <div className="spec-grid">{keys.map(key => {
      const {label, unit, min, max} = specifications[key];
      const presets = key === 'diameter' ? [1.75,2.85,3] : key === 'nominalG' ? [250,500,750,1000,2000] : null;
      return <label key={key} className={key === 'diameter' ? 'spec-wide' : ''}>{label}
        <span className="spec-input">
          <input type="number" step={unit === '°C' ? 1 : 'any'} inputMode={unit === '°C' ? 'numeric' : 'decimal'}
            min={min} max={max} list={presets ? id+key : undefined} value={draft[key] ?? ''}
            onChange={event => field(key,event.target.value === '' ? '' : event.target.valueAsNumber)} />
          <span>{unit}</span>
        </span>
        {presets && <datalist id={id+key}>{presets.map(n => <option key={n} value={n}/>)}</datalist>}
      </label>;
    })}</div>
  </fieldset>);
}

export function SpecSummary({profile}) {
  const rows = [];
  for (const key of ['nominalG','emptyG','diameter']) {
    if (profile[key] != null) rows.push([specifications[key].label,profile[key]+' '+specifications[key].unit]);
  }
  for (const [prefix,label] of [['nozzle','Nozzle'],['bed','Bed']]) {
    const lo = profile[prefix+'Min'], hi = profile[prefix+'Max'];
    if (lo != null || hi != null) {
      const range = lo == null ? 'Max '+hi : hi == null ? 'Min '+lo : lo === hi ? lo : lo+'–'+hi;
      rows.push([label,range+' °C']);
    }
  }
  if (!rows.length) return null;
  return <dl className="spec-summary">{rows.map(([label,value]) =>
    <div key={label}><dt>{label}</dt><dd>{value}</dd></div>)}</dl>;
}
