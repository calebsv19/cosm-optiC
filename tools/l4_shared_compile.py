"""Make dependency path escaping, adapted from qualified Ball L4 tooling."""
def escape(path):
    value = str(path)
    if any(c in value for c in '\n\r\0:%|;*?[]\\'):
        raise ValueError('unsupported dependency path: '+value)
    return value.replace('$','$$').replace('#','\\#').replace(' ','\\ ').replace('\t','\\\t')

