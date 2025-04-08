def sort_with_priority(priority_values: list[any]) -> callable:
    """
    Sort function that gives priority to specific values.
    Usage:
        sorted(data, key=sort_with_priority([1, 2, 3]))
    """

    def sort_key(x: any) -> tuple[int, any]:
        try:
            # Give defined sets priority, others sorted by default sort
            return (priority_values.index(x), x)
        except ValueError:
            return (len(priority_values), x)

    return sort_key
