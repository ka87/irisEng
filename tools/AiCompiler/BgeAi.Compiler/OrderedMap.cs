using System;
using System.Collections;
using System.Collections.Generic;
using System.Diagnostics.CodeAnalysis;

namespace BgeAi.Compiler;

public sealed class OrderedMap<TKey, TValue> : IEnumerable<KeyValuePair<TKey, TValue>>
    where TKey : notnull
{
    private readonly List<TKey> _order = new List<TKey>();
    private readonly Dictionary<TKey, TValue> _map = new Dictionary<TKey, TValue>();

    public int Count => _order.Count;

    public TValue this[TKey key]
    {
        get => _map[key];
        set
        {
            if (!_map.ContainsKey(key))
                _order.Add(key);
            _map[key] = value;
        }
    }

    public bool ContainsKey(TKey key) => _map.ContainsKey(key);

    public bool TryGetValue(TKey key, [MaybeNullWhen(false)] out TValue value) =>
        _map.TryGetValue(key, out value);

    public TValue? GetOrDefault(TKey key) =>
        _map.TryGetValue(key, out TValue? v) ? v : default;

    public bool Remove(TKey key)
    {
        if (!_map.Remove(key))
            return false;
        _order.Remove(key);
        return true;
    }

    public List<TKey> KeyList() => new List<TKey>(_order);

    public List<TValue> ValueList()
    {
        var outList = new List<TValue>(_order.Count);
        foreach (TKey k in _order)
            outList.Add(_map[k]);
        return outList;
    }

    public IEnumerator<KeyValuePair<TKey, TValue>> GetEnumerator()
    {
        foreach (TKey k in _order)
            yield return new KeyValuePair<TKey, TValue>(k, _map[k]);
    }

    IEnumerator IEnumerable.GetEnumerator() => GetEnumerator();
}
